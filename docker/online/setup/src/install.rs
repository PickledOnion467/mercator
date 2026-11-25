use serde::{Deserialize, Serialize};
use std::fs::{self, File};
use std::io::{Read, Seek, SeekFrom, Write};
use std::path::{Path, PathBuf};

type Result<T> = std::result::Result<T, String>;

const MAGIC: &[u8; 8] = b"VIC2RUST";
const RECORD: &str = "alice-engine-installed.json";
const REMOVER: &str = "Uninstall Project Alice Engine.exe";
const PROGRAM: &str = "launch_alice_engine.exe";
const KEY: &str = r"Software\Microsoft\Windows\CurrentVersion\Uninstall\AliceEngineFork";

#[derive(Serialize, Deserialize)]
struct Entry {
    path: String,
    size: u64,
}
#[derive(Serialize, Deserialize, Default)]
struct Record {
    files: Vec<String>,
    icons: Vec<PathBuf>,
}

// ---- what is attached: [program][zstd: u32 length, JSON list, contents][u64 size of that][magic] --------------------------------

fn own() -> Result<File> {
    File::open(std::env::current_exe().map_err(|e| e.to_string())?).map_err(|e| e.to_string())
}

/// Where the attached part begins and how long it is.
fn payload(file: &mut File) -> Option<(u64, u64)> {
    let end = file.seek(SeekFrom::End(0)).ok()?;
    let mut tail = [0u8; 16];
    file.seek(SeekFrom::Start(end.checked_sub(16)?)).ok()?;
    file.read_exact(&mut tail).ok()?;
    if &tail[8..] != MAGIC {
        return None;
    }
    let size = u64::from_le_bytes(tail[..8].try_into().ok()?);
    Some(((end - 16).checked_sub(size)?, size))
}

pub fn has_payload() -> bool {
    own().ok().and_then(|mut f| payload(&mut f)).is_some()
}

fn list(folder: &Path, out: &mut Vec<PathBuf>) {
    let Ok(entries) = fs::read_dir(folder) else { return };
    for entry in entries.flatten() {
        match entry.file_type() {
            Ok(t) if t.is_dir() => list(&entry.path(), out),
            Ok(t) if t.is_file() => out.push(entry.path()),
            _ => {}
        }
    }
}

/// Attaches the game of a folder to a copy of this program.
pub fn pack(game: &Path, output: &Path) -> Result<()> {
    let mut files = Vec::new();
    for name in ["AliceEngine.exe", PROGRAM, "alice_engine_connect.exe", "dbg_alice_engine.exe"] {
        if game.join(name).is_file() {
            files.push(game.join(name));
        } else if name != "dbg_alice_engine.exe" {
            return Err(format!("{name} is missing"));
        }
    }
    let mut assets = Vec::new();
    list(&game.join("assets"), &mut assets);
    // leftovers of development
    assets.retain(|f| {
        let n = f.file_name().unwrap_or_default().to_string_lossy().to_lowercase();
        !n.ends_with(".bak") && !n.contains("backup") && !n.contains(".before-")
    });
    assets.sort();
    files.extend(assets);
    let entries: Vec<Entry> = files
        .iter()
        .map(|f| Entry {
            path: f.strip_prefix(game).unwrap().to_string_lossy().replace('\\', "/"),
            size: f.metadata().map_or(0, |m| m.len()),
        })
        .collect();
    let mut program = Vec::new();
    let mut own = own()?;
    let end = payload(&mut own).map(|p| p.0).unwrap_or(own.metadata().map_err(|e| e.to_string())?.len());
    own.seek(SeekFrom::Start(0)).map_err(|e| e.to_string())?;
    own.take(end).read_to_end(&mut program).map_err(|e| e.to_string())?;

    let mut encoder = zstd::Encoder::new(Vec::new(), 19).map_err(|e| e.to_string())?;
    let head = serde_json::to_vec(&entries).unwrap();
    encoder.write_all(&(head.len() as u32).to_le_bytes()).and_then(|_| encoder.write_all(&head)).map_err(|e| e.to_string())?;
    for (file, entry) in files.iter().zip(&entries) {
        let data = fs::read(file).map_err(|e| format!("{}: {e}", file.display()))?;
        if data.len() as u64 != entry.size {
            return Err(format!("{} changed", entry.path));
        }
        encoder.write_all(&data).map_err(|e| e.to_string())?;
    }
    let packed = encoder.finish().map_err(|e| e.to_string())?;
    let mut out = File::create(output).map_err(|e| e.to_string())?;
    let parts: [&[u8]; 4] = [&program, &packed, &(packed.len() as u64).to_le_bytes(), MAGIC];
    for part in parts {
        out.write_all(part).map_err(|e| e.to_string())?;
    }
    println!("{} files, {} MB", entries.len(), (program.len() + packed.len()) >> 20);
    Ok(())
}

// ---- installing -----------------------------------------------------------------------------------------------------------

fn inside(path: &str) -> bool {
    !path.is_empty() && path.split('/').all(|p| !p.is_empty() && p != "." && p != ".." && !p.contains([':', '\\']))
}

/// A program that is running cannot be overwritten, but it can be moved out of the way.
fn replace(target: &Path, data: &[u8]) -> Result<()> {
    let failed = |e: std::io::Error| format!("{} could not be written ({e}). Close the game and try again.", target.display());
    fs::create_dir_all(target.parent().unwrap()).map_err(failed)?;
    let part = target.with_file_name(format!("{}.new", target.file_name().unwrap().to_string_lossy()));
    fs::write(&part, data).map_err(failed)?;
    if target.exists() && fs::remove_file(target).is_err() {
        let old = target.with_file_name(format!("{}.old", target.file_name().unwrap().to_string_lossy()));
        let _ = fs::remove_file(&old);
        fs::rename(target, &old).map_err(failed)?;
    }
    fs::rename(&part, target).map_err(failed)
}

pub fn is_writable(folder: &Path) -> bool {
    let test = folder.join("alice-engine-test.tmp");
    let ok = fs::write(&test, b"x").is_ok();
    let _ = fs::remove_file(test);
    ok
}

pub fn install(folder: &Path, desktop: bool, progress: &dyn Fn(f32)) -> Result<()> {
    let mut own = own()?;
    let (start, size) = payload(&mut own).ok_or("This file is incomplete. Download it again.")?;
    let damaged = |_| "This file is damaged. Download it again.".to_string();
    own.seek(SeekFrom::Start(start)).map_err(damaged)?;
    let mut input = zstd::Decoder::new(own.take(size)).map_err(damaged)?;
    let mut length = [0u8; 4];
    input.read_exact(&mut length).map_err(damaged)?;
    let mut head = vec![0u8; u32::from_le_bytes(length) as usize];
    input.read_exact(&mut head).map_err(damaged)?;
    let entries: Vec<Entry> = serde_json::from_slice(&head).map_err(|_| "This file is damaged. Download it again.".to_string())?;
    let total = entries.iter().map(|e| e.size).sum::<u64>().max(1);
    let mut record = previous(folder);
    let mut done = 0;
    for entry in &entries {
        if !inside(&entry.path) {
            return Err("This file is damaged. Download it again.".into());
        }
        let mut data = Vec::with_capacity(entry.size as usize);
        (&mut input).take(entry.size).read_to_end(&mut data).map_err(damaged)?;
        if data.len() as u64 != entry.size {
            return Err("This file is incomplete. Download it again.".into());
        }
        replace(&folder.join(&entry.path), &data)?;
        if !record.files.contains(&entry.path) {
            record.files.push(entry.path.clone());
        }
        done += entry.size;
        progress(done as f32 / total as f32);
    }
    // this program without what is attached
    let mut program = Vec::new();
    let mut me = self::own()?;
    me.seek(SeekFrom::Start(0)).map_err(damaged)?;
    me.take(start).read_to_end(&mut program).map_err(damaged)?;
    replace(&folder.join(REMOVER), &program)?;

    let mut places = Vec::new();
    if std::env::var_os("VIC2_SETUP_TEST").is_none() {
        places.extend(dirs::data_dir().map(|d| d.join(r"Microsoft\Windows\Start Menu\Programs")));
        if desktop {
            places.extend(dirs::desktop_dir());
        }
    } else {
        places.push(folder.to_path_buf());
    }
    for place in places {
        let icon = place.join("Project Alice Engine.lnk");
        if icon_to(&folder.join(PROGRAM), folder, &icon) && !record.icons.contains(&icon) {
            record.icons.push(icon);
        }
    }
    fs::write(folder.join(RECORD), serde_json::to_vec_pretty(&record).unwrap()).map_err(|e| e.to_string())?;
    register(folder, total >> 10);
    Ok(())
}

fn previous(folder: &Path) -> Record {
    fs::read(folder.join(RECORD)).ok().and_then(|t| serde_json::from_slice(&t).ok()).unwrap_or_default()
}

#[cfg(windows)]
fn icon_to(program: &Path, folder: &Path, icon: &Path) -> bool {
    let Ok(mut link) = mslnk::ShellLink::new(program) else { return false };
    link.set_working_dir(Some(folder.display().to_string()));
    link.set_icon_location(Some(program.display().to_string()));
    link.set_name(Some("Project Alice Engine".into()));
    link.create_lnk(icon).is_ok()
}
#[cfg(not(windows))]
fn icon_to(_: &Path, _: &Path, _: &Path) -> bool {
    false
}

/// "Apps & features"
#[cfg(windows)]
fn register(folder: &Path, kilobytes: u64) {
    if std::env::var_os("VIC2_SETUP_TEST").is_some() {
        return;
    }
    use winreg::{enums::HKEY_CURRENT_USER, RegKey};
    if let Ok((key, _)) = RegKey::predef(HKEY_CURRENT_USER).create_subkey(KEY) {
        let _ = key.set_value("DisplayName", &"Project Alice Engine");
        let _ = key.set_value("DisplayVersion", &env!("CARGO_PKG_VERSION"));
        let _ = key.set_value("Publisher", &"Project Alice");
        let _ = key.set_value("DisplayIcon", &folder.join(PROGRAM).display().to_string());
        let _ = key.set_value("InstallLocation", &folder.display().to_string());
        let _ = key.set_value("UninstallString", &format!("\"{}\"", folder.join(REMOVER).display()));
        let _ = key.set_value("EstimatedSize", &(kilobytes as u32));
        let _ = key.set_value("NoModify", &1u32);
        let _ = key.set_value("NoRepair", &1u32);
    }
}
#[cfg(not(windows))]
fn register(_: &Path, _: u64) {}

// ---- removing ---------------------------------------------------------------------------------------------------------------

pub fn own_folder() -> Option<PathBuf> {
    Some(std::env::current_exe().ok()?.parent()?.to_path_buf()).filter(|f| f.join(RECORD).is_file())
}

pub fn remove(folder: &Path) -> Result<()> {
    let record = previous(folder);
    if record.files.is_empty() {
        return Err("It is not installed here.".into());
    }
    let mut folders: Vec<PathBuf> = Vec::new();
    for path in record.files.iter().filter(|p| inside(p)) {
        let file = folder.join(path);
        if file.is_file() && fs::remove_file(&file).is_err() {
            return Err(format!("{path} is in use. Close the game and try again."));
        }
        let _ = fs::remove_file(folder.join(format!("{path}.old")));
        for parent in file.ancestors().skip(1).take_while(|p| *p != folder) {
            if !folders.contains(&parent.to_path_buf()) {
                folders.push(parent.to_path_buf());
            }
        }
    }
    folders.sort_by_key(|f| std::cmp::Reverse(f.components().count()));
    for f in folders {
        let _ = fs::remove_dir(f); // only if it is empty
    }
    for icon in record.icons.iter().filter(|i| i.file_name().map_or(false, |n| n == "Project Alice Engine.lnk")) {
        let _ = fs::remove_file(icon);
    }
    let _ = fs::remove_file(folder.join(RECORD));
    #[cfg(windows)]
    if std::env::var_os("VIC2_SETUP_TEST").is_none() {
        let _ = winreg::RegKey::predef(winreg::enums::HKEY_CURRENT_USER).delete_subkey_all(KEY);
    }
    #[cfg(windows)]
    remove_after_exit(&folder.join(REMOVER));
    Ok(())
}

#[cfg(windows)]
mod windows {
    #[link(name = "kernel32")]
    extern "system" {
        pub fn MoveFileExW(from: *const u16, to: *const u16, flags: u32) -> i32;
    }
    #[link(name = "shell32")]
    extern "system" {
        pub fn ShellExecuteW(window: isize, verb: *const u16, file: *const u16, args: *const u16, folder: *const u16, show: i32) -> isize;
    }
    pub fn wide(text: &str) -> Vec<u16> {
        text.encode_utf16().chain([0]).collect()
    }
}

/// This very program is running: out of the folder now, gone later.
#[cfg(windows)]
fn remove_after_exit(program: &Path) {
    let away = std::env::temp_dir().join(format!("alice-engine-removed-{}.exe", std::process::id()));
    if fs::rename(program, &away).is_ok() {
        // at the next start of Windows, if that is allowed; the temporary folder is cleaned in any case
        unsafe { windows::MoveFileExW(windows::wide(&away.display().to_string()).as_ptr(), std::ptr::null(), 4) };
    } else {
        let _ = fs::remove_file(program);
    }
}

/// Some folders may only be changed by an administrator; Windows asks.
pub fn restart_elevated(folder: &Path, removing: bool) -> bool {
    #[cfg(windows)]
    {
        let Ok(me) = std::env::current_exe() else { return false };
        let args = format!("{} \"{}\"", if removing { "--remove" } else { "--install" }, folder.display());
        use windows::*;
        return unsafe {
            ShellExecuteW(0, wide("runas").as_ptr(), wide(&me.display().to_string()).as_ptr(), wide(&args).as_ptr(), std::ptr::null(), 1) > 32
        };
    }
    #[cfg(not(windows))]
    {
        let _ = (folder, removing);
        false
    }
}

pub fn start(folder: &Path) {
    // through Explorer, so that the game does not inherit an administrator's rights
    let icon = previous(folder).icons.into_iter().next().unwrap_or_else(|| folder.join(PROGRAM));
    let _ = std::process::Command::new("explorer.exe").arg(icon).spawn();
}
