//! Started by Alice's multiplayer menu for a server with a website: brings mods, scenario and (after
//! asking) Alice itself to the server's version, starts the game, and carries its connection through the website.
//!
//!     alice_connect join <address> <player name>                        (game password in ALICE_CONNECT_PASSWORD)
//!     alice_connect publish <address> [--scenario FILE] [--play]      (owner password in ALICE_CONNECT_PASSWORD)
//!
//! Reports one line at a time: "S status", "E error", "LAUNCH".


use alice_online_common::*;
use futures_util::{SinkExt, StreamExt};
use reqwest::blocking::{Client, Response};
use reqwest::StatusCode;
use std::collections::{HashMap, HashSet};
use std::io::{Read, Write};

use std::net::{SocketAddr, TcpStream, ToSocketAddrs};
use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicU64, AtomicUsize, Ordering};
use std::sync::Mutex;
use std::time::{Duration, UNIX_EPOCH};
use tokio_tungstenite::tungstenite::{client::IntoClientRequest, Message};

type Result<T> = std::result::Result<T, String>;

fn say(kind: &str, text: &str) {
    let mut out = std::io::stdout();
    let _ = writeln!(out, "{kind} {text}");
    let _ = out.flush();
}
fn status(text: &str) {
    say("S", text);
}

// ---- folders -------------------------------------------------------------------------------------------------------------

fn game_folder() -> PathBuf {
    let chosen = std::env::var_os("ALICE_GAME_DIR").map(PathBuf::from);
    chosen.unwrap_or_else(|| std::env::current_exe().unwrap().parent().unwrap().to_path_buf())
}
fn data_folder(default: Option<PathBuf>) -> PathBuf {
    match std::env::var_os("ALICE_ENGINE_DATA_DIR") {
        Some(path) if !path.is_empty() => PathBuf::from(path),
        _ => default.unwrap_or_default().join("Project Alice Engine"),
    }
}
fn settings_folder() -> PathBuf {
    data_folder(dirs::data_local_dir())
}
fn scenario_folder() -> PathBuf {
    data_folder(dirs::document_dir()).join("scenarios")
}

/// Where a file of the server belongs on this computer. Scenarios are handled apart, since their names may collide.
fn local_path(game: &Path, path: &str) -> Result<PathBuf> {
    if !is_safe_path(path) {
        return Err(format!("The server names an invalid file: {path}"));
    }
    let (kind, rest) = path.split_once('/').unwrap();
    Ok(if kind == "client" { game.join(rest) } else { game.join(path) })
}

// ---- hashes of local files -------------------------------------------------------------------------------------------------

struct Hashes {
    known: Mutex<HashMap<String, (u64, u128, String)>>,
    file: PathBuf,
}
impl Hashes {
    fn load() -> Self {
        let file = settings_folder().join("online_hashes.json");
        let known = std::fs::read(&file).ok().and_then(|t| serde_json::from_slice(&t).ok()).unwrap_or_default();
        Hashes { known: Mutex::new(known), file }
    }
    fn of(&self, path: &Path) -> Option<(u64, String)> {
        let meta = path.metadata().ok()?;
        let time = meta.modified().ok()?.duration_since(UNIX_EPOCH).ok()?.as_nanos();
        let key = path.to_string_lossy().into_owned();
        if let Some((size, at, hash)) = self.known.lock().unwrap().get(&key) {
            if *size == meta.len() && *at == time {
                return Some((*size, hash.clone()));
            }
        }
        let hash = hash_file(path).ok()?;
        self.known.lock().unwrap().insert(key, (meta.len(), time, hash.clone()));
        Some((meta.len(), hash))
    }
    fn remember(&self, path: &Path, hash: &str) {
        let time = path.metadata().ok().and_then(|m| Some((m.len(), m.modified().ok()?.duration_since(UNIX_EPOCH).ok()?.as_nanos())));
        if let Some((size, time)) = time {
            self.known.lock().unwrap().insert(path.to_string_lossy().into_owned(), (size, time, hash.into()));
        }
    }
    fn store(&self) {
        let _ = std::fs::create_dir_all(self.file.parent().unwrap());
        let _ = std::fs::write(&self.file, serde_json::to_vec(&*self.known.lock().unwrap()).unwrap_or_default());
    }
}

/// Runs `work` for every item on several threads.
fn in_parallel<T: Sync>(items: &[T], threads: usize, work: impl Fn(&T) -> Result<()> + Sync) -> Result<()> {
    let next = AtomicUsize::new(0);
    let failure = Mutex::new(None);
    std::thread::scope(|scope| {
        for _ in 0..threads {
            scope.spawn(|| loop {
                let Some(item) = items.get(next.fetch_add(1, Ordering::Relaxed)) else { break };
                if failure.lock().unwrap().is_some() {
                    break;
                }
                if let Err(e) = work(item) {
                    failure.lock().unwrap().get_or_insert(e);
                }
            });
        }
    });
    failure.into_inner().unwrap().map_or(Ok(()), Err)
}

// ---- the website -----------------------------------------------------------------------------------------------------------

struct Site {
    address: String,
    /// where the website really is, found once at the beginning
    target: SocketAddr,
    client: Client,
    key: String,
}

fn normalise(text: &str) -> Result<String> {
    let text = text.trim().trim_end_matches('/');
    let address = if text.contains("://") { text.to_string() } else { format!("https://{text}") };
    let url = reqwest::Url::parse(&address).map_err(|_| "This is not a valid address.".to_string())?;
    let host = url.host_str().unwrap_or("");
    // logins and programs must not travel unencrypted
    if url.scheme() != "https" && !(url.scheme() == "http" && matches!(host, "127.0.0.1" | "localhost")) {
        return Err("The address must begin with https://".into());
    }
    Ok(url.origin().ascii_serialization())
}

fn encode(password: &str) -> String {
    password.bytes().map(|b| format!("%{b:02x}")).collect()
}

/// The first of several addresses that answers.
fn reachable(addresses: &[SocketAddr]) -> Option<SocketAddr> {
    let (sender, receiver) = std::sync::mpsc::channel();
    for address in addresses.iter().copied() {
        let sender = sender.clone();
        std::thread::spawn(move || {
            if TcpStream::connect_timeout(&address, Duration::from_secs(4)).is_ok() {
                let _ = sender.send(address);
            }
        });
    }
    drop(sender);
    receiver.recv().ok()
}

fn is_cloudflare(address: &SocketAddr) -> bool {
    match address.ip() {
        std::net::IpAddr::V4(ip) => {
            let o = ip.octets();
            (o[0] == 104 && (16..28).contains(&o[1])) || (o[0] == 172 && (64..72).contains(&o[1])) || (o[0] == 188 && o[1] == 114 && o[2] >= 96)
        }
        std::net::IpAddr::V6(ip) => ip.segments()[0] == 0x2606 && ip.segments()[1] == 0x4700,
    }
}

/// Some VPNs and networks hand out addresses that do not work. Then a public directory is asked, over https.
fn locate(address: &str) -> Result<SocketAddr> {
    let url = reqwest::Url::parse(address).map_err(|_| "This is not a valid address.".to_string())?;
    let host = url.host_str().unwrap_or("").to_string();
    let port = url.port_or_known_default().unwrap_or(443);
    let usual: Vec<SocketAddr> = (host.trim_matches(['[', ']']), port).to_socket_addrs().map(|a| a.collect()).unwrap_or_default();
    if let Some(found) = reachable(&usual) {
        return Ok(found);
    }
    status("Looking for another way to the server...");
    // one that really brings the page, not only a connection
    let proven = |addresses: &[SocketAddr]| {
        let (sender, receiver) = std::sync::mpsc::channel();
        for target in addresses.iter().copied() {
            let (sender, host, address) = (sender.clone(), host.clone(), address.to_string());
            std::thread::spawn(move || {
                for _ in 0..2 {
                    let client = Client::builder().no_proxy().resolve(&host, target).connect_timeout(Duration::from_secs(4)).timeout(Duration::from_secs(6)).build();
                    if client.ok().and_then(|c| c.get(&address).send().ok()).map_or(false, |r| r.status().is_success()) {
                        let _ = sender.send(target);
                        break;
                    }
                }
            });
        }
        drop(sender);
        receiver.recv().ok()
    };
    let client = Client::builder().no_proxy().connect_timeout(Duration::from_secs(5)).timeout(Duration::from_secs(8)).build().map_err(|e| e.to_string())?;
    for directory in ["https://1.1.1.1/dns-query", "https://8.8.8.8/resolve"] {
        let reply = client.get(directory).query(&[("name", host.as_str()), ("type", "A")]).header("accept", "application/dns-json").send();
        let Ok(Ok(answer)) = reply.map(|r| r.json::<serde_json::Value>()) else { continue };
        let others: Vec<SocketAddr> = answer["Answer"]
            .as_array()
            .into_iter()
            .flatten()
            .filter(|a| a["type"] == 1)
            .filter_map(|a| Some(SocketAddr::new(a["data"].as_str()?.parse().ok()?, port)))
            .filter(|a| !usual.contains(a))
            .collect();
        if let Some(found) = proven(&others) {
            return Ok(found);
        }
    }
    // Websites at Cloudflare can be reached through any of its entrances; the certificate shows that it is the right one.
    if port == 443 && usual.iter().any(is_cloudflare) {
        let entrances = ["104.21.64.1", "172.67.128.1", "188.114.96.1", "104.21.0.1"].map(|a| SocketAddr::new(a.parse().unwrap(), port));
        if let Some(found) = proven(&entrances) {
            return Ok(found);
        }
    }
    Err(if usual.is_empty() { "There is no server with this name." } else { "The server cannot be reached. Is a VPN in the way?" }.into())
}

impl Site {
    fn new(address: &str) -> Result<Site> {
        let address = normalise(address)?;
        status("Contacting the server...");
        let target = locate(&address)?;
        let host = reqwest::Url::parse(&address).ok().and_then(|u| u.host_str().map(str::to_string)).unwrap_or_default();
        let client = Client::builder()
            .resolve(&host, target)
            .redirect(reqwest::redirect::Policy::none())
            .connect_timeout(Duration::from_secs(8))
            .timeout(Duration::from_secs(600))
            .user_agent("alice_engine_connect")
            .build()
            .map_err(|e| e.to_string())?;
        let key = encode(&std::env::var("ALICE_CONNECT_PASSWORD").unwrap_or_default());
        Ok(Site { address, target, client, key })
    }

    fn send(&self, path: &str, body: Option<(Vec<u8>, &'static str)>) -> Result<Response> {
        let url = format!("{}{path}", self.address);
        for attempt in 0.. {
            let request = match &body {
                Some((data, kind)) => self.client.post(&url).body(data.clone()).header("content-type", *kind),
                None => self.client.get(&url),
            }
            .header("x-alice-key", &self.key);
            match request.send() {
                Ok(r) if r.status().is_success() => return Ok(r),
                Ok(r) if r.status().is_server_error() && r.status() != StatusCode::INTERNAL_SERVER_ERROR && attempt < 3 => {}
                Ok(r) => {
                    let code = r.status();
                    let text: String = r.text().unwrap_or_default().chars().filter(|c| !c.is_control()).take(100).collect();
                    let from_gateway = !text.contains('<') && !text.is_empty();
                    return Err(if from_gateway { text } else { format!("The website answers {code}.") });
                }
                Err(_) if attempt < 3 => {}
                Err(e) if e.is_connect() => return Err("The website cannot be reached.".into()),
                Err(e) => return Err(format!("The connection failed: {}", e.without_url())),
            }
            std::thread::sleep(Duration::from_secs(1 << attempt));
        }
        unreachable!()
    }

    fn fetch(&self, path: &str, body: Option<(Vec<u8>, &'static str)>) -> Result<Vec<u8>> {
        Ok(self.send(path, body)?.bytes().map_err(|_| "The connection was interrupted.".to_string())?.to_vec())
    }
    fn fetch_packed<T: serde::de::DeserializeOwned>(&self, path: &str) -> Result<T> {
        let data = zstd::decode_all(&self.fetch(path, None)?[..]).map_err(|e| e.to_string())?;
        serde_json::from_slice(&data).map_err(|_| "The server's answer is not understood.".into())
    }
    fn post_json(&self, path: &str, value: &serde_json::Value) -> Result<Vec<u8>> {
        self.fetch(path, Some((serde_json::to_vec(value).unwrap(), "application/json")))
    }

    fn open(&self) -> Result<Info> {
        let info: Info = self.send("/api/info", None)?.json().map_err(|_| "This address is not an Alice server.".to_string())?;
        if info.protocol != PROTOCOL {
            return Err("The server needs another version. Get it from its website.".into());
        }
        Ok(info)
    }
}

// ---- Windows ---------------------------------------------------------------------------------------------------------------

#[cfg(windows)]
mod windows {
    #[link(name = "user32")]
    extern "system" {
        fn MessageBoxW(window: isize, text: *const u16, title: *const u16, kind: u32) -> i32;
    }
    fn wide(text: &str) -> Vec<u16> {
        text.encode_utf16().chain([0]).collect()
    }
    pub fn ask(text: &str) -> bool {
        // yes/no, question mark, in front; "no" is preselected
        unsafe { MessageBoxW(0, wide(text).as_ptr(), wide("Project Alice").as_ptr(), 0x4 | 0x20 | 0x100 | 0x10000 | 0x40000) == 6 }
    }
}

fn ask(text: &str) -> bool {
    if let Ok(answer) = std::env::var("ALICE_CONNECT_ANSWER") {
        return answer == "yes"; // tests
    }
    #[cfg(windows)]
    return windows::ask(text);
    #[cfg(not(windows))]
    {
        let _ = text;
        false
    }
}

// ---- downloading -------------------------------------------------------------------------------------------------------------

fn batches(entries: &[FileEntry]) -> Vec<Vec<FileEntry>> {
    let mut out: Vec<Vec<FileEntry>> = Vec::new();
    let mut size = 0;
    for entry in entries {
        match out.last_mut() {
            Some(last) if size + entry.size <= BATCH_BYTES && last.len() < BATCH_FILES => {
                last.push(entry.clone());
                size += entry.size;
            }
            _ => {
                out.push(vec![entry.clone()]);
                size = entry.size;
            }
        }
    }
    out
}

fn place(target: &Path, data: &[u8], backup: Option<PathBuf>) -> Result<()> {
    let failed = |e: std::io::Error| format!("{} cannot be written: {e}", target.display());
    std::fs::create_dir_all(target.parent().unwrap()).map_err(failed)?;
    let part = target.with_file_name(format!("{}.part", target.file_name().unwrap().to_string_lossy()));
    std::fs::write(&part, data).map_err(failed)?;
    if target.exists() {
        // a program that is running can be moved away, but not be overwritten
        if let Some(backup) = backup {
            std::fs::create_dir_all(backup.parent().unwrap()).map_err(failed)?;
            std::fs::rename(target, &backup).map_err(failed)?;
        }
    }
    std::fs::rename(&part, target).map_err(failed)
}

fn download(site: &Site, hashes: &Hashes, label: &str, entries: &[FileEntry], target: impl Fn(&FileEntry) -> Result<(PathBuf, Option<PathBuf>)> + Sync) -> Result<()> {
    let total: u64 = entries.iter().map(|e| e.size).sum::<u64>().max(1);
    let done = AtomicU64::new(0);
    let shown = AtomicU64::new(u64::MAX);
    let show = || {
        let percent = done.load(Ordering::Relaxed) * 100 / total;
        if shown.swap(percent, Ordering::Relaxed) != percent {
            status(&format!("{label}: {percent}% of {} MB", total.div_ceil(1 << 20)));
        }
    };
    show();
    in_parallel(&batches(entries), 4, |batch| {
        let paths: Vec<&str> = batch.iter().map(|e| e.path.as_str()).collect();
        let packed = site.post_json("/api/files", &serde_json::json!(paths))?;
        let mut input = zstd::Decoder::new(&packed[..]).map_err(|e| e.to_string())?;
        for entry in batch {
            let mut data = Vec::new();
            (&mut input).take(entry.size).read_to_end(&mut data).map_err(|_| "A download was damaged. Try again.".to_string())?;
            if data.len() as u64 != entry.size || hash_bytes(&data) != entry.sha256 {
                return Err("A download was damaged, or the server was just updated. Try again.".into());
            }
            let (file, backup) = target(entry)?;
            place(&file, &data, backup)?;
            hashes.remember(&file, &entry.sha256);
            done.fetch_add(entry.size, Ordering::Relaxed);
            show();
        }
        Ok(())
    })
}

fn different(game: &Path, hashes: &Hashes, entries: Vec<FileEntry>) -> Result<Vec<FileEntry>> {
    let out = Mutex::new(Vec::new());
    in_parallel(&entries, 8, |entry| {
        let file = local_path(game, &entry.path)?;
        if hashes.of(&file).map_or(true, |(size, hash)| size != entry.size || hash != entry.sha256) {
            out.lock().unwrap().push(entry.clone());
        }
        Ok(())
    })?;
    let mut out = out.into_inner().unwrap();
    out.sort_by(|a, b| a.path.cmp(&b.path));
    Ok(out)
}

fn find_scenario(hashes: &Hashes, wanted: &FileEntry) -> Option<String> {
    let files = list_files(&scenario_folder());
    let same_size = files.iter().filter(|f| f.metadata().map_or(false, |m| m.len() == wanted.size));
    same_size.filter(|f| f.parent() == Some(&scenario_folder())).find(|f| hashes.of(f).map_or(false, |h| h.1 == wanted.sha256)).map(|f| f.file_name().unwrap().to_string_lossy().into_owned())
}

/// Brings this computer to the server's versions; returns the name of the scenario file.
fn prepare(site: &Site, game: &Path) -> Result<String> {
    status("Comparing files...");
    let mut manifest: Vec<FileEntry> = site.fetch_packed("/api/manifest")?;
    if let Some(bad) = manifest.iter().find(|e| !is_safe_path(&e.path)) {
        return Err(format!("The server names an invalid file: {}", bad.path));
    }
    let hashes = Hashes::load();
    let mut part = |kind: &str| {
        let (some, rest) = std::mem::take(&mut manifest).into_iter().partition(|e| e.path.starts_with(kind));
        manifest = rest;
        some
    };
    let scenario: Vec<FileEntry> = part("scenario/");
    let client = different(game, &hashes, part("client/"))?;
    let mods = different(game, &hashes, part("mod/"))?;
    hashes.store();
    let Some(scenario) = scenario.into_iter().next() else { return Err("The server has no scenario yet.".into()) };

    let seconds = std::time::SystemTime::now().duration_since(UNIX_EPOCH).map_or(0, |d| d.as_secs());
    let backup = game.join("alice-backup").join(seconds.to_string());
    if !client.is_empty() {
        let size = client.iter().map(|e| e.size).sum::<u64>().div_ceil(1 << 20);
        let question = format!(
            "The server {} uses another version of Project Alice ({} files, {size} MB).\n\nInstall that version now? This replaces programs on this computer, so only do it if you trust the owner of the server.\n\nThe present files are kept in alice-backup.",
            site.address,
            client.len()
        );
        if !ask(&question) {
            return Err("Not joined: the versions of Alice differ.".into());
        }
    }
    let target = |e: &FileEntry| Ok((local_path(game, &e.path)?, Some(backup.join(&e.path))));
    if !mods.is_empty() {
        download(site, &hashes, "Mods", &mods, target)?;
    }
    if !client.is_empty() {
        download(site, &hashes, "Alice", &client, target)?;
    }
    let name = match find_scenario(&hashes, &scenario) {
        Some(name) => name,
        None => {
            let name = format!("online-{}.bin", &scenario.sha256[..8]);
            let file = scenario_folder().join(&name);
            download(site, &hashes, "Scenario", std::slice::from_ref(&scenario), |_| Ok((file.clone(), None)))?;
            name
        }
    };
    hashes.store();
    Ok(name)
}

// ---- joining -----------------------------------------------------------------------------------------------------------------

async fn carry(site_address: String, target: SocketAddr, key: String, game: tokio::net::TcpStream) -> Result<()> {
    use tokio::io::{AsyncReadExt, AsyncWriteExt};
    let url = format!("{}/relay", site_address.replacen("http", "ws", 1));
    let mut request = url.into_client_request().map_err(|e| e.to_string())?;
    request.headers_mut().insert("x-alice-key", key.parse().map_err(|_| "bad password".to_string())?);
    let stream = tokio::net::TcpStream::connect(target).await.map_err(|e| e.to_string())?;
    let _ = stream.set_nodelay(true);
    let (socket, _) = tokio_tungstenite::client_async_tls(request, stream).await.map_err(|e| e.to_string())?;
    let _ = game.set_nodelay(true);
    let (mut to_server, mut from_server) = socket.split();
    let (mut from_game, mut to_game) = game.into_split();
    let up = async {
        let mut buffer = vec![0u8; 1 << 16];
        let mut beat = tokio::time::interval(Duration::from_secs(25));
        loop {
            let message = tokio::select! {
                read = from_game.read(&mut buffer) => match read {
                    Ok(n) if n > 0 => Message::Binary(buffer[..n].to_vec()),
                    _ => break,
                },
                _ = beat.tick() => Message::Ping(vec![]),
            };
            if to_server.send(message).await.is_err() {
                break;
            }
        }
        let _ = to_server.close().await;
    };
    let down = async {
        while let Some(Ok(message)) = from_server.next().await {
            match message {
                Message::Binary(data) => {
                    if to_game.write_all(&data).await.is_err() {
                        break;
                    }
                }
                Message::Close(_) => break,
                _ => {}
            }
        }
    };
    tokio::select! { _ = up => {}, _ = down => {} }
    Ok(())
}

fn join(address: &str, name: &str) -> Result<()> {
    let game = game_folder();
    let site = Site::new(address)?;
    let info = site.open()?;
    if info.scenario.is_none() {
        return Err("The server has no scenario yet.".into());
    }
    let scenario = prepare(&site, &game)?;
    if info.game.is_null() {
        return Err("The game on the server is not running.".into());
    }

    let runtime = tokio::runtime::Runtime::new().map_err(|e| e.to_string())?;
    let listener = runtime.block_on(tokio::net::TcpListener::bind("127.0.0.1:0")).map_err(|e| e.to_string())?;
    let port = listener.local_addr().map_err(|e| e.to_string())?.port();
    let (web, target, key) = (site.address.clone(), site.target, site.key.clone());
    runtime.spawn(async move {
        while let Ok((socket, _)) = listener.accept().await {
            tokio::spawn(carry(web.clone(), target, key.clone(), socket));
        }
    });

    let mut command = std::process::Command::new(game.join("AliceEngine.exe"));
    command.current_dir(&game).arg(&scenario).args(["-join", &format!("127.0.0.1:{port}"), "-name", name]);
    let password = std::env::var("ALICE_CONNECT_PASSWORD").unwrap_or_default();
    if !password.is_empty() {
        command.args(["-password", &password]);
    }
    command.env_remove("ALICE_CONNECT_PASSWORD");
    if let Ok(extra) = std::env::var("ALICE_CONNECT_ARGS") {
        command.args(extra.split(' ')); // tests
    }
    command.stdin(std::process::Stdio::null()).stdout(std::process::Stdio::null()).stderr(std::process::Stdio::null());
    let mut child = command.spawn().map_err(|e| format!("Alice could not be started: {e}"))?;
    say("LAUNCH", "");
    let _ = child.wait();
    Ok(())
}

// ---- publishing --------------------------------------------------------------------------------------------------------------

/// Copies that development left behind; the installer leaves the same ones out.
fn is_leftover(path: &str) -> bool {
    let name = path.rsplit('/').next().unwrap_or("").to_lowercase();
    name.ends_with(".bak") || name.contains("backup") || name.contains(".before-")
}

fn publish(args: &[String]) -> Result<()> {
    let game = game_folder();
    let site = Site::new(&args[0])?;
    let info = site.open()?;
    if !info.admin {
        return Err("This is not the owner's password.".into());
    }
    let folder = scenario_folder();
    let chosen = args.iter().position(|a| a == "--scenario").and_then(|i| args.get(i + 1)).cloned();
    let scenario = match chosen {
        Some(name) => name,
        None => list_files(&folder)
            .into_iter()
            .filter(|f| f.parent() == Some(&folder) && f.extension().map_or(false, |e| e == "bin"))
            .max_by_key(|f| f.metadata().and_then(|m| m.modified()).ok())
            .and_then(|f| f.file_name().map(|n| n.to_string_lossy().into_owned()))
            .ok_or("No scenario has been made yet.")?,
    };
    let mods = scenario_mods(&folder.join(&scenario)).map_err(|e| format!("{scenario}: {e}"))?;
    status(&format!("Scenario {scenario}, mods: {}", if mods.is_empty() { "none".into() } else { mods.join(", ") }));

    let mut local: Vec<(String, PathBuf)> = vec![(format!("scenario/{scenario}"), folder.join(&scenario))];
    // the other dates this scenario can be started on
    let key = scenario_key(&folder.join(&scenario));
    let saves = data_folder(dirs::document_dir()).join("saved games");
    let mut starts: HashMap<String, (std::time::SystemTime, PathBuf)> = HashMap::new();
    for file in list_files(&saves) {
        let name = file.file_name().unwrap_or_default().to_string_lossy().into_owned();
        if name.starts_with("bookmark_") && file.parent() == Some(&saves) && scenario_key(&file) == key {
            if let (Some(date), Ok(time)) = (date_in_name(&name), file.metadata().and_then(|m| m.modified())) {
                let best = starts.entry(date).or_insert((time, file.clone()));
                if time > best.0 {
                    *best = (time, file);
                }
            }
        }
    }
    for (_, file) in starts.into_values() {
        local.push((format!("start/{}", file.file_name().unwrap_or_default().to_string_lossy()), file));
    }
    for m in &mods {
        let file = game.join("mod").join(format!("{m}.mod"));
        if file.is_file() {
            local.push((format!("mod/{m}.mod"), file));
        }
        for file in list_files(&game.join("mod").join(m)) {
            match relative(&game, &file).filter(|p| is_safe_path(p)) {
                Some(path) => local.push((path, file)),
                None => status(&format!("left out: {}", file.display())),
            }
        }
    }
    for name in ["AliceEngine.exe", "launch_alice_engine.exe", "alice_engine_connect.exe", "dbg_alice_engine.exe"] {
        if game.join(name).is_file() {
            local.push((format!("client/{name}"), game.join(name)));
        }
    }
    let setup = game.join("Project Alice Engine Setup.exe");
    if setup.is_file() {
        local.push(("setup/Project Alice Engine Setup.exe".into(), setup));
    }
    for file in list_files(&game.join("assets")) {
        if let Some(path) = relative(&game, &file).map(|p| format!("client/{p}")).filter(|p| is_safe_path(p) && !is_leftover(p)) {
            local.push((path, file));
        }
    }

    status("Comparing files...");
    let remote: Vec<FileEntry> = site.fetch_packed("/api/admin/manifest")?;
    let known: HashMap<&str, &FileEntry> = remote.iter().map(|e| (e.path.as_str(), e)).collect();
    let hashes = Hashes::load();
    let changed = Mutex::new(Vec::new());
    in_parallel(&local, 8, |(path, file)| {
        let (size, sha256) = hashes.of(file).ok_or_else(|| format!("{} cannot be read.", file.display()))?;
        if known.get(path.as_str()).map_or(true, |e| e.size != size || e.sha256 != sha256) {
            changed.lock().unwrap().push(FileEntry { path: path.clone(), size, sha256 });
        }
        Ok(())
    })?;
    hashes.store();
    let mut changed = changed.into_inner().unwrap();
    changed.sort_by(|a, b| a.path.cmp(&b.path));
    let files: HashMap<String, PathBuf> = local.into_iter().collect();

    let total = changed.iter().map(|e| e.size).sum::<u64>().max(1);
    let done = AtomicU64::new(0);
    in_parallel(&batches(&changed), 3, |batch| {
        let head = serde_json::to_vec(batch).unwrap();
        let mut body = zstd::Encoder::new(Vec::new(), 6).map_err(|e| e.to_string())?;
        let mut add = |data: &[u8]| body.write_all(data).map_err(|e| e.to_string());
        add(&(head.len() as u32).to_le_bytes())?;
        add(&head)?;
        for entry in batch {
            add(&std::fs::read(&files[&entry.path]).map_err(|e| e.to_string())?)?;
        }
        site.fetch("/api/admin/upload", Some((body.finish().map_err(|e| e.to_string())?, "application/zstd")))?;
        let size: u64 = batch.iter().map(|e| e.size).sum();
        let now = done.fetch_add(size, Ordering::Relaxed) + size;
        status(&format!("Uploaded {}% of {} MB", now * 100 / total, total.div_ceil(1 << 20)));
        Ok(())
    })?;
    // files that the mod no longer has would otherwise be handed out for ever
    let keep: HashSet<&str> = files.keys().map(String::as_str).collect();
    let old: Vec<&str> = remote
        .iter()
        .map(|e| e.path.as_str())
        .filter(|p| !keep.contains(p) && (p.starts_with("client/") || mods.iter().any(|m| p.starts_with(&format!("mod/{m}/")))))
        .collect();
    for some in old.chunks(2000) {
        site.post_json("/api/admin/remove", &serde_json::json!(some))?;
    }
    status(&format!("{} files uploaded, {} old ones removed", changed.len(), old.len()));
    if args.iter().any(|a| a == "--play") {
        site.post_json("/api/admin/activate", &serde_json::json!({"scenario": scenario}))?;
        status("The server now plays it.");
    } else {
        status("Choose it on the website to play it.");
    }
    Ok(())
}

fn main() {
    let args: Vec<String> = std::env::args().skip(1).collect();
    let result = match args.first().map(String::as_str) {
        Some("join") if args.len() == 3 => join(&args[1], &args[2]),
        Some("publish") if args.len() >= 2 => publish(&args[1..]),
        _ => Err("alice_connect join ADDRESS NAME | publish ADDRESS [--scenario FILE] [--play]".into()),
    };
    if let Err(text) = result {
        say("E", &text);
        std::process::exit(1);
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn addresses() {
        assert_eq!(normalise("alice.example.com/").unwrap(), "https://alice.example.com");
        assert_eq!(normalise("https://a.b/x").unwrap(), "https://a.b");
        assert!(normalise("http://a.b").is_err());
        assert!(normalise("http://127.0.0.1:80").is_ok());
        assert!(normalise("ftp://a.b").is_err());
    }

    #[test]
    fn batches_keep_their_limits() {
        let entry = |size| FileEntry { path: "mod/a".into(), size, sha256: String::new() };
        let sizes = vec![entry(BATCH_BYTES + 5), entry(1), entry(BATCH_BYTES - 1), entry(1)];
        let out = batches(&sizes);
        assert_eq!(out.iter().map(Vec::len).collect::<Vec<_>>(), [1, 2, 1]);
        assert_eq!(batches(&vec![entry(0); BATCH_FILES + 1]).len(), 2);
    }
}
