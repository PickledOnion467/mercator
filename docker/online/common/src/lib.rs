//! What the gateway and the players' helper agree on.
use serde::{Deserialize, Serialize};
use sha2::{Digest, Sha256};
use std::io::{self, Read};
use std::path::{Path, PathBuf};

pub const PROTOCOL: u32 = 2;
/// Uncompressed size of one batch of files; Cloudflare accepts request bodies of up to 100 MB.
pub const BATCH_BYTES: u64 = 32 << 20;
pub const BATCH_FILES: usize = 400;

#[derive(Clone, Debug, Serialize, Deserialize, PartialEq)]
pub struct FileEntry {
    /// "mod/GFM/common/x.txt", "mod/GFM.mod", "scenario/1234.bin" or "client/AliceEngine.exe"
    pub path: String,
    pub size: u64,
    pub sha256: String,
}

#[derive(Clone, Debug, Serialize, Deserialize, Default)]
pub struct Info {
    pub protocol: u32,
    pub admin: bool,
    /// file name of the scenario being played
    pub scenario: Option<String>,
    pub mods: Vec<String>,
    pub game: serde_json::Value,
    pub scenarios: Vec<ScenarioInfo>,
    pub saves: Vec<SaveInfo>,
}

#[derive(Clone, Debug, Serialize, Deserialize, Default)]
pub struct ScenarioInfo {
    pub file: String,
    pub mods: Vec<String>,
    #[serde(default)]
    pub starts: Vec<Start>,
}

/// A date that a scenario can be started on. Without a file it is the scenario's own.
#[derive(Clone, Debug, Serialize, Deserialize, Default, PartialEq)]
pub struct Start {
    pub date: String,
    pub file: String,
}

#[derive(Clone, Debug, Serialize, Deserialize, Default)]
pub struct SaveInfo {
    pub file: String,
    pub date: String,
    pub auto: bool,
    /// seconds since 1970
    pub saved: u64,
}

/// Scenarios, and the saves and start dates that belong to them, carry the same 64 bytes here.
pub fn scenario_key(path: &Path) -> Option<Vec<u8>> {
    let mut start = Vec::new();
    std::fs::File::open(path).ok()?.take(84).read_to_end(&mut start).ok()?;
    (start.len() == 84).then(|| start[20..].to_vec())
}

/// "1835-02-24" from names like "autosave_GFM_1835-02-24.bin" or "bookmark_xyz-1836-1-1.bin".
pub fn date_in_name(name: &str) -> Option<String> {
    let stem = name.strip_suffix(".bin")?;
    let digits = |t: &str, most: usize| !t.is_empty() && t.len() <= most && t.bytes().all(|b| b.is_ascii_digit());
    let parts: Vec<&str> = stem.split(['-', '_']).collect();
    let d = parts.windows(3).rev().find(|w| digits(w[0], 4) && w[0].len() == 4 && digits(w[1], 2) && digits(w[2], 2))?;
    Some(format!("{}-{:0>2}-{:0>2}", d[0], d[1], d[2]))
}

pub fn hash_file(path: &Path) -> io::Result<String> {
    let mut file = std::fs::File::open(path)?;
    let mut hasher = Sha256::new();
    let mut buffer = vec![0u8; 1 << 20];
    loop {
        let n = file.read(&mut buffer)?;
        if n == 0 {
            break;
        }
        hasher.update(&buffer[..n]);
    }
    Ok(hex(&hasher.finalize()))
}

pub fn hash_bytes(data: &[u8]) -> String {
    hex(&Sha256::digest(data))
}

fn hex(data: &[u8]) -> String {
    data.iter().map(|b| format!("{b:02x}")).collect()
}

/// True for relative paths that stay inside one of the three known places on every operating system.
pub fn is_safe_path(path: &str) -> bool {
    let parts: Vec<&str> = path.split('/').collect();
    if parts.len() < 2 || path.len() > 400 {
        return false;
    }
    for part in &parts {
        let stem = part.split('.').next().unwrap_or("").to_ascii_lowercase();
        let reserved = matches!(stem.as_str(), "con" | "prn" | "aux" | "nul")
            || (stem.len() == 4 && (stem.starts_with("com") || stem.starts_with("lpt")) && stem.as_bytes()[3].is_ascii_digit());
        if part.is_empty()
            || reserved
            || part.ends_with('.')
            || part.ends_with(' ')
            || part.chars().any(|c| (c as u32) < 32 || "\\:*?\"<>|".contains(c))
        {
            return false;
        }
    }
    match parts[0] {
        "scenario" => parts.len() == 2 && parts[1].ends_with(".bin"),
        "start" => parts.len() == 2 && parts[1].starts_with("bookmark_") && parts[1].ends_with(".bin"),
        "mod" => !is_program(path),
        "client" => true,
        "setup" => parts.len() == 2 && parts[1].ends_with(".exe"),
        _ => false,
    }
}

/// Mods are data; nothing in them is ever something Windows would run.
pub fn is_program(path: &str) -> bool {
    let extension = path.rsplit('.').next().unwrap_or("").to_ascii_lowercase();
    matches!(
        extension.as_str(),
        "exe" | "dll" | "com" | "scr" | "bat" | "cmd" | "ps1" | "psm1" | "vbs" | "vbe" | "js" | "jse" | "wsf" | "wsh" | "hta" | "msi"
            | "msp" | "lnk" | "url" | "pif" | "cpl" | "reg" | "jar" | "sys" | "ocx" | "asi"
    )
}

/// Names of the mod folders that a scenario was made with, read from the start of the file.
pub fn scenario_mods(path: &Path) -> io::Result<Vec<String>> {
    let mut start = Vec::new();
    std::fs::File::open(path)?.take(1 << 16).read_to_end(&mut start)?;
    Ok(parse_mods(&start).unwrap_or_default())
}

fn parse_mods(data: &[u8]) -> Option<Vec<String>> {
    let word = |at: usize| Some(u32::from_le_bytes(data.get(at..at + 4)?.try_into().ok()?) as usize);
    let header = word(0)?;
    let length = word(4 + header)?;
    let text = data.get(8 + header..8 + header + length.checked_mul(2)?)?;
    let units: Vec<u16> = text.chunks_exact(2).map(|c| u16::from_le_bytes([c[0], c[1]])).collect();
    let text = String::from_utf16_lossy(&units).replace('\\', "/");
    let mut mods: Vec<String> = Vec::new();
    for part in text.split([';', '?']) {
        if let Some(rest) = part.strip_prefix("./mod/") {
            let name = rest.split('/').next().unwrap_or("").to_string();
            if !name.is_empty() && !mods.contains(&name) && is_safe_path(&format!("mod/{name}")) {
                mods.push(name);
            }
        }
    }
    Some(mods)
}

/// Every file below a folder, as paths with forward slashes relative to it.
pub fn list_files(folder: &Path) -> Vec<PathBuf> {
    fn walk(folder: &Path, out: &mut Vec<PathBuf>) {
        let Ok(entries) = std::fs::read_dir(folder) else { return };
        for entry in entries.flatten() {
            match entry.file_type() {
                Ok(kind) if kind.is_dir() => walk(&entry.path(), out),
                Ok(kind) if kind.is_file() => out.push(entry.path()),
                _ => {}
            }
        }
    }
    let mut out = Vec::new();
    walk(folder, &mut out);
    out.sort();
    out
}

pub fn relative(base: &Path, path: &Path) -> Option<String> {
    let parts: Option<Vec<&str>> = path.strip_prefix(base).ok()?.components().map(|c| c.as_os_str().to_str()).collect();
    Some(parts?.join("/"))
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn unsafe_paths_are_refused() {
        for bad in [
            "mod/../x", "../mod/x", "mod//x", "/mod/x", "mod/C:x", "mod/a\\..\\b", "mod/x.exe", "mod/x.DLL", "mod/nul.txt", "mod/a./b",
            "mod/a /b", "scenario/a/b.bin", "scenario/a.txt", "other/x", "mod", "start/GFM_1836-01-01.bin", "start/a/bookmark_x.bin", "client/../x", "mod/com1.txt", "mod/a\nb",
        ] {
            assert!(!is_safe_path(bad), "{bad}");
        }
        for good in ["mod/GFM/common/a b.txt", "mod/Napoleon's Legacy_Remake.mod", "scenario/259E40B6-0.bin", "client/assets/x.gui"] {
            assert!(is_safe_path(good), "{good}");
        }
    }

    #[test]
    fn dates_in_names() {
        for (name, date) in [
            ("autosave_GFM_1835-02-24.bin", Some("1835-02-24")),
            ("GFM_1835-02-24_ENG_2.bin", Some("1835-02-24")),
            ("Napoleon-s-Legacy-Remake_1805-12-02.bin", Some("1805-12-02")),
            ("bookmark_aaaaaaaaglaeojge-1836-1-1.bin", Some("1836-01-01")),
            ("autosave_3.bin", None),
        ] {
            assert_eq!(date_in_name(name).as_deref(), date, "{name}");
        }
    }

    #[test]
    fn mods_are_read_from_the_header() {
        let text = ";.;.\\mod\\GFM?.\\history\\;.\\events\\;";
        let mut data = 80u32.to_le_bytes().to_vec();
        data.extend([0u8; 80]);
        data.extend((text.len() as u32).to_le_bytes());
        data.extend(text.encode_utf16().flat_map(|u| u.to_le_bytes()));
        assert_eq!(parse_mods(&data), Some(vec!["GFM".to_string()]));
        assert_eq!(parse_mods(&data[..90]), None);
    }
}
