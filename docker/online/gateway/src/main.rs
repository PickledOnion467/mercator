//! Website, file downloads and the encrypted way to the game, for a server behind Cloudflare Access.
mod auth;

use alice_online_common::*;
use auth::{Check, Login, User};
use axum::{
    body::{Body, Bytes},
    extract::{
        ws::{Message, WebSocket, WebSocketUpgrade},
        ConnectInfo, DefaultBodyLimit, Query, Request, State,
    },
    http::{header, HeaderMap, StatusCode},
    middleware::{self, Next},
    response::{Html, IntoResponse, Response},
    routing::{get, post},
    Extension, Json, Router,
};
use futures_util::{SinkExt, StreamExt};
use serde::{Deserialize, Serialize};
use std::{
    collections::{BTreeMap, HashMap},
    io::{Read, Write},
    path::{Path, PathBuf},
    sync::{Arc, Mutex},
    time::{Duration, Instant, UNIX_EPOCH},
};
use tokio::{
    io::{AsyncBufReadExt, AsyncReadExt, AsyncWriteExt, BufReader},
    net::TcpStream,
};

struct App {
    data: PathBuf,
    game: String,
    control: String,
    login: Login,
    home_is_owner: bool,
    gateway: Option<std::net::IpAddr>,
    /// one-time permissions to download, since a link cannot carry the password
    tickets: Mutex<HashMap<String, Instant>>,
    /// known hashes: path -> (size, time of change, hash)
    hashes: Mutex<HashMap<String, (u64, u128, String)>>,
    zip_lock: tokio::sync::Mutex<()>,
}
type Shared = Arc<App>;

struct Failure(StatusCode, String);
impl IntoResponse for Failure {
    fn into_response(self) -> Response {
        (self.0, self.1).into_response()
    }
}
fn bad(text: impl Into<String>) -> Failure {
    Failure(StatusCode::BAD_REQUEST, text.into())
}
fn broken(e: impl std::fmt::Display) -> Failure {
    Failure(StatusCode::INTERNAL_SERVER_ERROR, e.to_string())
}
type Answer<T> = Result<T, Failure>;

async fn blocking<T: Send + 'static>(f: impl FnOnce() -> Answer<T> + Send + 'static) -> Answer<T> {
    tokio::task::spawn_blocking(f).await.map_err(broken)?
}

impl App {
    /// Where a file of the protocol lives on the server.
    fn local(&self, path: &str) -> Option<PathBuf> {
        if !is_safe_path(path) {
            return None;
        }
        let (kind, rest) = path.split_once('/')?;
        let base = match kind {
            "scenario" => "scenarios",
            "start" => "saved games",
            other => other,
        };
        Some(self.data.join(base).join(rest))
    }

    fn active_scenario(&self) -> Option<String> {
        let named = std::fs::read_to_string(self.data.join("active.txt")).unwrap_or_default().trim().to_string();
        (is_safe_path(&format!("scenario/{named}")) && self.data.join("scenarios").join(&named).is_file()).then_some(named)
    }

    fn scenarios(&self) -> Vec<ScenarioInfo> {
        let saved = self.save_files();
        let mut found: Vec<_> = std::fs::read_dir(self.data.join("scenarios"))
            .into_iter()
            .flatten()
            .flatten()
            .filter_map(|e| {
                let file = e.file_name().into_string().ok().filter(|f| f.ends_with(".bin"))?;
                let time = e.metadata().ok()?.modified().ok()?;
                let mods = scenario_mods(&e.path()).unwrap_or_default();
                let key = scenario_key(&e.path())?;
                let mut starts = vec![Start { date: self.first_date(&mods), file: String::new() }];
                for (_, name, _) in saved.iter().filter(|s| s.1.starts_with("bookmark_") && s.2 == key) {
                    if let Some(date) = date_in_name(name).filter(|d| !starts.iter().any(|s| s.date == *d)) {
                        starts.push(Start { date, file: name.clone() });
                    }
                }
                starts.sort_by(|a, b| a.date.cmp(&b.date));
                Some((time, ScenarioInfo { mods, file, starts }))
            })
            .collect();
        found.sort_by(|a, b| b.0.cmp(&a.0));
        found.into_iter().map(|x| x.1).collect()
    }

    /// A scenario is made for the first date that the mod lists.
    fn first_date(&self, mods: &[String]) -> String {
        for m in mods {
            let text = std::fs::read(self.data.join("mod").join(m).join("common/bookmarks.txt")).unwrap_or_default();
            if let Some(date) = first_bookmark(&String::from_utf8_lossy(&text)) {
                return date;
            }
        }
        "1836-01-01".into()
    }

    /// Time, name and scenario of everything in the folder for saves, newest first.
    fn save_files(&self) -> Vec<(std::time::SystemTime, String, Vec<u8>)> {
        let mut found: Vec<_> = std::fs::read_dir(self.data.join("saved games"))
            .into_iter()
            .flatten()
            .flatten()
            .filter_map(|e| Some((e.metadata().ok()?.modified().ok()?, e.file_name().into_string().ok()?, scenario_key(&e.path())?)))
            .filter(|e| e.1.ends_with(".bin"))
            .collect();
        found.sort_by(|a, b| b.0.cmp(&a.0));
        found
    }

    fn saves(&self) -> Vec<SaveInfo> {
        let Some(key) = self.active_scenario().and_then(|s| scenario_key(&self.data.join("scenarios").join(s))) else { return vec![] };
        self.save_files()
            .into_iter()
            .filter(|s| s.2 == key && !s.1.starts_with("bookmark_"))
            .map(|(time, file, _)| SaveInfo {
                date: date_in_name(&file).unwrap_or_default(),
                auto: file.starts_with("autosave_"),
                saved: time.duration_since(UNIX_EPOCH).map_or(0, |d| d.as_secs()),
                file,
            })
            .collect()
    }

    fn entry(&self, protocol_path: String, file: &Path) -> Option<FileEntry> {
        let meta = file.metadata().ok()?;
        let time = meta.modified().ok()?.duration_since(UNIX_EPOCH).ok()?.as_nanos();
        if let Some((size, at, hash)) = self.hashes.lock().unwrap().get(&protocol_path) {
            if *size == meta.len() && *at == time {
                return Some(FileEntry { path: protocol_path, size: *size, sha256: hash.clone() });
            }
        }
        let hash = hash_file(file).ok()?;
        self.hashes.lock().unwrap().insert(protocol_path.clone(), (meta.len(), time, hash.clone()));
        Some(FileEntry { path: protocol_path, size: meta.len(), sha256: hash })
    }

    fn remember(&self, protocol_path: &str, file: &Path, hash: &str) {
        let time = file.metadata().ok().and_then(|m| Some((m.len(), m.modified().ok()?.duration_since(UNIX_EPOCH).ok()?.as_nanos())));
        if let Some((size, time)) = time {
            self.hashes.lock().unwrap().insert(protocol_path.into(), (size, time, hash.into()));
        }
    }

    /// With a scenario, what a player of it needs; without, everything on the server.
    fn manifest(&self, scenario: Option<&str>) -> Vec<FileEntry> {
        let mut out = BTreeMap::new();
        let mut add = |kind: &str, base: &Path, folder: &Path| {
            for file in list_files(folder) {
                if let Some(path) = relative(base, &file).map(|r| format!("{kind}/{r}")).filter(|p| is_safe_path(p)) {
                    if let Some(entry) = self.entry(path.clone(), &file) {
                        out.insert(path, entry);
                    }
                }
            }
        };
        let (mods, client) = (self.data.join("mod"), self.data.join("client"));
        add("client", &client, &client);
        let mut single = Vec::new();
        match scenario {
            None => {
                add("mod", &mods, &mods);
                let folder = self.data.join("scenarios");
                add("scenario", &folder, &folder);
                let folder = self.data.join("saved games");
                add("start", &folder, &folder);
                let folder = self.data.join("setup");
                add("setup", &folder, &folder);
            }
            Some(name) => {
                single.push(format!("scenario/{name}"));
                for m in scenario_mods(&self.data.join("scenarios").join(name)).unwrap_or_default() {
                    add("mod", &mods, &mods.join(&m));
                    single.push(format!("mod/{m}.mod"));
                }
            }
        }
        for path in single {
            if let Some(entry) = self.local(&path).and_then(|file| self.entry(path.clone(), &file)) {
                out.insert(path, entry);
            }
        }
        self.store_hashes();
        out.into_values().collect()
    }

    fn store_hashes(&self) {
        let text = serde_json::to_vec(&*self.hashes.lock().unwrap()).unwrap_or_default();
        let _ = std::fs::write(self.data.join("hashes.tmp"), text).and_then(|_| std::fs::rename(self.data.join("hashes.tmp"), self.data.join("hashes.json")));
    }

    async fn status(&self) -> serde_json::Value {
        match tokio::time::timeout(Duration::from_secs(5), self.command("status")).await {
            Ok(Ok(text)) => serde_json::from_str(&text).unwrap_or_default(),
            _ => serde_json::Value::Null,
        }
    }

    async fn command(&self, line: &str) -> Answer<String> {
        if line.contains(['\n', '\r']) {
            return Err(bad("one line only"));
        }
        let work = async {
            let mut socket = TcpStream::connect(&self.control).await?;
            socket.write_all(format!("{line}\n").as_bytes()).await?;
            let mut reply = String::new();
            BufReader::new(socket).take(1 << 20).read_line(&mut reply).await?;
            std::io::Result::Ok(reply.trim().to_string())
        };
        match tokio::time::timeout(Duration::from_secs(90), work).await {
            Ok(Ok(reply)) => Ok(reply),
            _ => Err(Failure(StatusCode::BAD_GATEWAY, "the game is not running".into())),
        }
    }
}

async fn guard(State(app): State<Shared>, ConnectInfo(peer): ConnectInfo<std::net::SocketAddr>, mut request: Request, next: Next) -> Response {
    let path = request.uri().path().to_string();
    let mut response = if path == "/" || path == "/download" {
        next.run(request).await // the page itself holds no secrets, and a download has its ticket
    } else {
        let headers = request.headers();
        let text = |name: &str| headers.get(name).and_then(|v| v.to_str().ok()).unwrap_or("").to_string();
        // set by Cloudflare; without it everybody counts as one visitor
        let from = text("cf-connecting-ip");
        let check = match decode(&text("x-alice-key")) {
            _ if app.home_is_owner && auth::is_home(peer.ip(), app.gateway, headers) => Check::Welcome(User { admin: true }),
            Some(password) => app.login.check(&from, &password),
            None => Check::Wrong,
        };
        match check {
            Check::Wait => (StatusCode::TOO_MANY_REQUESTS, "Too many wrong passwords. Wait ten minutes.").into_response(),
            Check::Wrong => (StatusCode::UNAUTHORIZED, "Wrong password.").into_response(),
            Check::Welcome(user) if path.starts_with("/api/admin/") && !user.admin => {
                (StatusCode::FORBIDDEN, "This needs the owner's password.").into_response()
            }
            Check::Welcome(user) => {
                request.extensions_mut().insert(user);
                next.run(request).await
            }
        }
    };
    let h = response.headers_mut();
    h.insert("x-content-type-options", "nosniff".parse().unwrap());
    h.insert("x-frame-options", "DENY".parse().unwrap());
    h.insert("referrer-policy", "no-referrer".parse().unwrap());
    h.insert("cache-control", "no-store".parse().unwrap());
    h.insert("content-security-policy", "default-src 'self'; style-src 'unsafe-inline'; script-src 'unsafe-inline'; frame-ancestors 'none'".parse().unwrap());
    response
}

/// Headers hold plain characters only, so passwords travel as %XX.
fn decode(text: &str) -> Option<String> {
    let mut out = Vec::new();
    let mut bytes = text.bytes();
    while let Some(b) = bytes.next() {
        out.push(if b == b'%' {
            let pair = [bytes.next()?, bytes.next()?];
            u8::from_str_radix(std::str::from_utf8(&pair).ok()?, 16).ok()?
        } else {
            b
        });
    }
    String::from_utf8(out).ok()
}

async fn ticket(State(app): State<Shared>) -> Answer<String> {
    let mut bytes = [0u8; 24];
    getrandom::fill(&mut bytes).map_err(broken)?;
    let name: String = bytes.iter().map(|b| format!("{b:02x}")).collect();
    let mut tickets = app.tickets.lock().unwrap();
    tickets.retain(|_, at| at.elapsed() < Duration::from_secs(60));
    tickets.insert(name.clone(), Instant::now());
    Ok(name)
}

async fn info(State(app): State<Shared>, Extension(user): Extension<User>) -> Json<Info> {
    let game = app.status().await;
    let a = app.clone();
    let (scenario, scenarios, saves) =
        tokio::task::spawn_blocking(move || (a.active_scenario(), a.scenarios(), a.saves())).await.unwrap_or_default();
    let mods = scenarios.iter().find(|s| Some(&s.file) == scenario.as_ref()).map(|s| s.mods.clone()).unwrap_or_default();
    Json(Info {
        protocol: PROTOCOL,
        admin: user.admin,
        scenario,
        mods,
        game,
        scenarios: if user.admin { scenarios } else { vec![] },
        saves: if user.admin { saves } else { vec![] },
    })
}

async fn manifest(State(app): State<Shared>) -> Answer<Response> {
    let body = blocking(move || {
        let scenario = app.active_scenario().ok_or_else(|| Failure(StatusCode::NOT_FOUND, "no scenario on the server yet".into()))?;
        pack(&app.manifest(Some(&scenario)))
    })
    .await?;
    Ok(([(header::CONTENT_TYPE, "application/zstd")], body).into_response())
}

async fn full_manifest(State(app): State<Shared>) -> Answer<Response> {
    let body = blocking(move || pack(&app.manifest(None))).await?;
    Ok(([(header::CONTENT_TYPE, "application/zstd")], body).into_response())
}

fn pack(value: &impl Serialize) -> Answer<Vec<u8>> {
    zstd::encode_all(&serde_json::to_vec(value).map_err(broken)?[..], 3).map_err(broken)
}

/// The contents of the requested files, one after the other, compressed together.
async fn files(State(app): State<Shared>, Json(paths): Json<Vec<String>>) -> Answer<Response> {
    let body = blocking(move || {
        if paths.len() > BATCH_FILES {
            return Err(bad("too many files at once"));
        }
        let mut total = 0;
        let mut encoder = zstd::Encoder::new(Vec::new(), 3).map_err(broken)?;
        for path in &paths {
            let file = app.local(path).ok_or_else(|| bad(format!("not a valid path: {path}")))?;
            let mut file = std::fs::File::open(file).map_err(|_| Failure(StatusCode::NOT_FOUND, path.clone()))?;
            total += file.metadata().map_err(broken)?.len();
            if total > BATCH_BYTES && paths.len() > 1 {
                return Err(bad("too much at once"));
            }
            std::io::copy(&mut file, &mut encoder).map_err(broken)?;
        }
        encoder.finish().map_err(broken)
    })
    .await?;
    Ok(([(header::CONTENT_TYPE, "application/zstd")], body).into_response())
}

/// u32 length, JSON list of entries, then their contents; all compressed.
async fn upload(State(app): State<Shared>, body: Bytes) -> Answer<String> {
    blocking(move || {
        let mut input = zstd::Decoder::new(&body[..]).map_err(broken)?;
        let mut length = [0u8; 4];
        input.read_exact(&mut length).map_err(|_| bad("incomplete"))?;
        let length = u32::from_le_bytes(length) as usize;
        if length > 4 << 20 {
            return Err(bad("header too long"));
        }
        let mut header = vec![0u8; length];
        input.read_exact(&mut header).map_err(|_| bad("incomplete"))?;
        let entries: Vec<FileEntry> = serde_json::from_slice(&header).map_err(|_| bad("header unreadable"))?;
        let total: u64 = entries.iter().map(|e| e.size).sum();
        if entries.len() > BATCH_FILES || (total > BATCH_BYTES && entries.len() > 1) || total > 1 << 30 {
            return Err(bad("too much at once"));
        }
        for entry in &entries {
            let target = app.local(&entry.path).ok_or_else(|| bad(format!("not a valid path: {}", entry.path)))?;
            let mut data = Vec::with_capacity(entry.size as usize);
            (&mut input).take(entry.size).read_to_end(&mut data).map_err(|_| bad("incomplete"))?;
            if data.len() as u64 != entry.size || hash_bytes(&data) != entry.sha256 {
                return Err(bad(format!("damaged: {}", entry.path)));
            }
            std::fs::create_dir_all(target.parent().unwrap()).map_err(broken)?;
            let part = target.with_file_name(format!("{}.part", target.file_name().unwrap().to_string_lossy()));
            std::fs::write(&part, data).and_then(|_| std::fs::rename(&part, &target)).map_err(broken)?;
            app.remember(&entry.path, &target, &entry.sha256);
        }
        Ok("ok".into())
    })
    .await
}

async fn remove(State(app): State<Shared>, Json(paths): Json<Vec<String>>) -> Answer<String> {
    blocking(move || {
        for path in &paths {
            // scenarios and saves are never removed from afar
            if path.starts_with("scenario/") {
                return Err(bad("scenarios stay"));
            }
            let file = app.local(path).ok_or_else(|| bad("not a valid path"))?;
            let _ = std::fs::remove_file(file);
        }
        Ok("ok".into())
    })
    .await
}

#[derive(Deserialize)]
struct Command {
    command: String,
}
async fn command(State(app): State<Shared>, Json(c): Json<Command>) -> Answer<String> {
    let verb = c.command.split(' ').next().unwrap_or("");
    if !matches!(verb, "save" | "speed" | "start" | "lobby" | "kick" | "new" | "load") {
        return Err(bad("unknown command"));
    }
    if verb != "load" {
        return app.command(&c.command).await;
    }
    let file = c.command[verb.len()..].trim().to_string();
    if !app.saves().iter().any(|s| s.file == file) {
        return Err(bad("there is no such save"));
    }
    // loading happens in the lobby; what is being played is kept first
    if app.status().await["in_game"] == true {
        app.command("autosave").await?;
        app.command("lobby").await?;
        for _ in 0..50 {
            tokio::time::sleep(Duration::from_millis(100)).await;
            if app.status().await["in_game"] == false {
                break;
            }
        }
    }
    let reply = app.command(&c.command).await?;
    if reply == "ok" {
        std::fs::write(app.data.join("start.txt"), &file).map_err(broken)?;
    }
    Ok(reply)
}

#[derive(Deserialize)]
struct DeleteSave {
    file: String,
}
async fn delete_save(State(app): State<Shared>, Json(d): Json<DeleteSave>) -> Answer<String> {
    blocking(move || {
        // only what the list shows: never start dates, other files or other folders
        if !app.saves().iter().any(|s| s.file == d.file) {
            return Err(bad("there is no such save"));
        }
        std::fs::remove_file(app.data.join("saved games").join(&d.file)).map_err(broken)?;
        // a restart must not begin anew because the save it was to start from is gone
        let start = app.data.join("start.txt");
        if std::fs::read_to_string(&start).unwrap_or_default() == d.file {
            std::fs::write(&start, "latest").map_err(broken)?;
        }
        Ok("deleted".into())
    })
    .await
}

#[derive(Deserialize)]
struct Activate {
    scenario: String,
    #[serde(default)]
    new_game: bool,
    /// with new_game: one of the scenario's start dates, or empty for its own
    #[serde(default)]
    start: String,
}
/// Saves, stops the game, and lets the container's loop start it again with the chosen scenario.
async fn activate(State(app): State<Shared>, Json(a): Json<Activate>) -> Answer<String> {
    let file = app.local(&format!("scenario/{}", a.scenario)).filter(|f| f.is_file()).ok_or_else(|| bad("there is no such scenario"))?;
    drop(file);
    let info = app.scenarios().into_iter().find(|s| s.file == a.scenario).unwrap_or_default();
    if a.new_game && !info.starts.iter().any(|s| s.file == a.start) {
        return Err(bad("there is no such start date"));
    }
    let start = match (a.new_game, a.start.is_empty()) {
        (false, _) => "latest".to_string(),
        (true, true) => "new".to_string(),
        (true, false) => a.start.clone(),
    };
    // A game that has got anywhere is kept for good when a new one begins; otherwise the autosave is enough.
    let date = app.status().await["date"].as_str().map(plain_date).unwrap_or_default();
    let begun = !date.is_empty() && !app.scenarios().iter().any(|s| s.starts.iter().any(|x| x.date == date));
    if begun {
        let _ = app.command(if a.new_game { "save" } else { "autosave" }).await;
    }
    let _ = app.command("quit").await;
    for _ in 0..100 {
        tokio::time::sleep(Duration::from_millis(100)).await;
        if TcpStream::connect(&app.control).await.is_err() {
            break; // ended, and done with saving: what is written now is newer than every save of the old game
        }
    }
    std::fs::write(app.data.join("active.txt"), &a.scenario).map_err(broken)?;
    std::fs::write(app.data.join("start.txt"), start).map_err(broken)?;
    Ok("ok".into())
}

/// Saves and ends the game; the container's loop starts it again, with the newest Alice and at the same date.
async fn restart(State(app): State<Shared>) -> Answer<String> {
    let before = app.status().await["date"].as_str().unwrap_or_default().to_string();
    if app.command("autosave").await.is_err() {
        return Err(Failure(StatusCode::BAD_GATEWAY, "The game is not running; it starts by itself within a few seconds.".into()));
    }
    let _ = app.command("quit").await;
    let mut ended = false;
    for _ in 0..120 {
        tokio::time::sleep(Duration::from_millis(500)).await;
        let status = app.status().await;
        if status.is_null() {
            ended = true;
        } else if ended {
            return Ok(format!("Restarted at {}.", status["date"].as_str().unwrap_or(&before)));
        }
    }
    Err(broken("The game did not come back within a minute."))
}

/// "1835.2.4" as "1835-02-04"
fn plain_date(text: &str) -> String {
    let p: Vec<&str> = text.split('.').collect();
    if p.len() == 3 { format!("{}-{:0>2}-{:0>2}", p[0], p[1], p[2]) } else { String::new() }
}

fn first_bookmark(text: &str) -> Option<String> {
    text.lines().find_map(|l| {
        let (name, value) = l.split('#').next()?.split_once('=')?;
        (name.trim() == "date").then(|| plain_date(value.trim().trim_matches('"'))).filter(|d| !d.is_empty())
    })
}

#[derive(Deserialize)]
struct Ticket {
    ticket: String,
}
async fn download(State(app): State<Shared>, Query(q): Query<Ticket>) -> Answer<Response> {
    let valid = app.tickets.lock().unwrap().remove(&q.ticket).map_or(false, |at| at.elapsed() < Duration::from_secs(60));
    if !valid {
        return Err(Failure(StatusCode::FORBIDDEN, "Go back to the page and press the button again.".into()));
    }
    // the installer, if there is one
    let setup = std::fs::read_dir(app.data.join("setup")).into_iter().flatten().flatten().map(|e| e.path()).find(|p| p.extension().map_or(false, |e| e == "exe"));
    if let Some(path) = setup {
        let file = tokio::fs::File::open(&path).await.map_err(broken)?;
        let length = file.metadata().await.map_err(broken)?.len();
        return Ok((
            [
                (header::CONTENT_TYPE, "application/octet-stream".to_string()),
                (header::CONTENT_DISPOSITION, "attachment; filename=\"Project Alice Engine Setup.exe\"".to_string()),
                (header::CONTENT_LENGTH, length.to_string()),
            ],
            Body::from_stream(tokio_util::io::ReaderStream::with_capacity(file, 1 << 18)),
        )
            .into_response());
    }
    let _one_at_a_time = app.zip_lock.lock().await;
    let a = app.clone();
    let path = blocking(move || {
        let folder = a.data.join("client");
        let files = list_files(&folder);
        if files.is_empty() {
            return Err(Failure(StatusCode::NOT_FOUND, "the owner has not uploaded Alice yet".into()));
        }
        let target = a.data.join("alice.zip");
        let newest = files.iter().filter_map(|f| f.metadata().ok()?.modified().ok()).max();
        let is_current = target.metadata().ok().and_then(|m| m.modified().ok()).zip(newest).map_or(false, |(zip, n)| zip > n);
        if !is_current {
            let part = a.data.join("alice.zip.part");
            let mut zip = zip::ZipWriter::new(std::fs::File::create(&part).map_err(broken)?);
            for file in &files {
                let Some(name) = relative(&folder, file) else { continue };
                zip.start_file(name, zip::write::SimpleFileOptions::default()).map_err(broken)?;
                let mut input = std::fs::File::open(file).map_err(broken)?;
                std::io::copy(&mut input, &mut zip).map_err(broken)?;
            }
            zip.finish().map_err(broken)?.flush().map_err(broken)?;
            std::fs::rename(&part, &target).map_err(broken)?;
        }
        Ok(target)
    })
    .await?;
    let file = tokio::fs::File::open(path).await.map_err(broken)?;
    let length = file.metadata().await.map_err(broken)?.len();
    Ok((
        [
            (header::CONTENT_TYPE, "application/zip".to_string()),
            (header::CONTENT_DISPOSITION, "attachment; filename=\"Alice.zip\"".to_string()),
            (header::CONTENT_LENGTH, length.to_string()),
        ],
        Body::from_stream(tokio_util::io::ReaderStream::with_capacity(file, 1 << 18)),
    )
        .into_response())
}

async fn relay(State(app): State<Shared>, headers: HeaderMap, upgrade: WebSocketUpgrade) -> Response {
    if headers.contains_key(header::ORIGIN) {
        return (StatusCode::FORBIDDEN, "only for Alice itself").into_response(); // a website in somebody's browser
    }
    upgrade.on_upgrade(move |socket| async move {
        if let Ok(game) = TcpStream::connect(&app.game).await {
            let _ = game.set_nodelay(true);
            pump(socket, game).await;
        }
    })
}

async fn pump(socket: WebSocket, game: TcpStream) {
    let (mut to_player, mut from_player) = socket.split();
    let (mut from_game, mut to_game) = game.into_split();
    let down = async {
        let mut buffer = vec![0u8; 1 << 16];
        let mut beat = tokio::time::interval(Duration::from_secs(25)); // an idle connection would be closed on the way
        loop {
            let message = tokio::select! {
                read = from_game.read(&mut buffer) => match read {
                    Ok(n) if n > 0 => Message::Binary(buffer[..n].to_vec()),
                    _ => break,
                },
                _ = beat.tick() => Message::Ping(vec![]),
            };
            if to_player.send(message).await.is_err() {
                break;
            }
        }
        let _ = to_player.close().await;
    };
    let up = async {
        while let Some(Ok(message)) = from_player.next().await {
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
    tokio::select! { _ = down => {}, _ = up => {} }
}

#[cfg(test)]
mod tests {
    #[test]
    fn start_dates() {
        let text = "# date = 1800.1.1\nbookmark = {\n name = \"A\"\n date = 1830.1.1\n}\nbookmark = { \n date = 1836.1.1 }";
        assert_eq!(super::first_bookmark(text).as_deref(), Some("1830-01-01"));
        assert_eq!(super::first_bookmark(""), None);
    }

    #[test]
    fn passwords_in_headers() {
        assert_eq!(super::decode("a%20%C3%A4%25").as_deref(), Some("a \u{e4}%"));
        assert_eq!(super::decode("%zz"), None);
        assert_eq!(super::decode("%2"), None);
    }
}

#[tokio::main]
async fn main() {
    let env = |name: &str, default: &str| std::env::var(name).ok().filter(|v| !v.is_empty()).unwrap_or_else(|| default.into());
    let data = PathBuf::from(env("DATA", "/data"));
    let hashes = std::fs::read(data.join("hashes.json")).ok().and_then(|t| serde_json::from_slice(&t).ok()).unwrap_or_default();
    let app = Arc::new(App {
        game: env("GAME", "127.0.0.1:19840"),
        control: env("CONTROL", "127.0.0.1:29850"),
        login: Login::new(&env("PASSWORD", ""), &env("OWNER_PASSWORD", "")),
        tickets: Default::default(),
        home_is_owner: env("LAN_ADMIN", "on") != "off",
        gateway: auth::gateway(),
        hashes: Mutex::new(hashes),
        zip_lock: Default::default(),
        data,
    });
    println!("{}", app.login.describe());
    if app.home_is_owner && app.gateway.is_some() {
        println!("website: open to the owner from the home network (LAN_ADMIN=off changes that)");
    }
    // so that the first visitor need not wait for it
    let a = app.clone();
    std::thread::spawn(move || a.manifest(None));
    let router = Router::new()
        .route("/", get(|| async { Html(include_str!("page.html")) }))
        .route("/api/ticket", post(ticket))
        .route("/download", get(download))
        .route("/relay", get(relay))
        .route("/api/info", get(info))
        .route("/api/manifest", get(manifest))
        .route("/api/files", post(files))
        .route("/api/admin/manifest", get(full_manifest))
        .route("/api/admin/upload", post(upload))
        .route("/api/admin/remove", post(remove))
        .route("/api/admin/command", post(command))
        .route("/api/admin/delete", post(delete_save))
        .route("/api/admin/activate", post(activate))
        .route("/api/admin/restart", post(restart))
        .layer(DefaultBodyLimit::max(100 << 20))
        .layer(middleware::from_fn_with_state(app.clone(), guard))
        .with_state(app);
    let listen = env("LISTEN", "0.0.0.0:8080");
    let listener = tokio::net::TcpListener::bind(&listen).await.expect("the website's port is taken");
    println!("website: listening on {listen}");
    axum::serve(listener, router.into_make_service_with_connect_info::<std::net::SocketAddr>()).await.unwrap();
}
