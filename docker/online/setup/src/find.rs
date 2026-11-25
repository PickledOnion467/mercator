//! Where Victoria II is.
use std::path::{Path, PathBuf};

fn is_game(folder: &Path) -> bool {
    folder.join("v2game.exe").is_file() && folder.join("map").join("provinces.bmp").is_file() && folder.join("common").is_dir()
}

/// The folder itself, or one that people are likely to point at instead.
pub fn game_in(folder: &Path) -> Option<PathBuf> {
    let tries = [
        folder.to_path_buf(),
        folder.join("Victoria 2"),
        folder.join("Victoria II"),
        folder.join("common").join("Victoria 2"),
        folder.join("steamapps").join("common").join("Victoria 2"),
    ];
    tries.into_iter().chain(folder.ancestors().skip(1).take(3).map(Path::to_path_buf)).find(|f| is_game(f))
}

/// "path" lines of Steam's list of libraries.
fn libraries(text: &str) -> Vec<PathBuf> {
    text.lines()
        .filter_map(|l| {
            let parts: Vec<&str> = l.split('"').collect();
            (parts.len() >= 4 && parts[1] == "path").then(|| PathBuf::from(parts[3].replace("\\\\", "\\")))
        })
        .collect()
}

#[cfg(windows)]
pub fn game() -> Option<PathBuf> {
    use winreg::{enums::*, RegKey};
    let mut places: Vec<PathBuf> = Vec::new();
    let (user, machine) = (RegKey::predef(HKEY_CURRENT_USER), RegKey::predef(HKEY_LOCAL_MACHINE));
    let mut steam: Vec<PathBuf> = Vec::new();
    for (root, key, name) in [
        (&user, r"Software\Valve\Steam", "SteamPath"),
        (&machine, r"SOFTWARE\WOW6432Node\Valve\Steam", "InstallPath"),
        (&machine, r"SOFTWARE\Valve\Steam", "InstallPath"),
    ] {
        if let Ok(path) = root.open_subkey(key).and_then(|k| k.get_value::<String, _>(name)) {
            steam.push(PathBuf::from(path.replace('/', "\\")));
        }
    }
    for s in &steam {
        places.push(s.clone());
        for list in [s.join("steamapps").join("libraryfolders.vdf"), s.join("config").join("libraryfolders.vdf")] {
            places.extend(libraries(&std::fs::read_to_string(list).unwrap_or_default()));
        }
    }
    // the entries of "Apps & features", GOG and the old discs among them
    for key in [r"SOFTWARE\WOW6432Node\GOG.com\Games", r"SOFTWARE\GOG.com\Games"] {
        if let Ok(games) = machine.open_subkey(key) {
            for id in games.enum_keys().flatten() {
                if let Ok(path) = games.open_subkey(&id).and_then(|k| k.get_value::<String, _>("path")) {
                    places.push(path.into());
                }
            }
        }
    }
    for (root, key) in [
        (&machine, r"SOFTWARE\WOW6432Node\Microsoft\Windows\CurrentVersion\Uninstall"),
        (&machine, r"SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall"),
        (&user, r"Software\Microsoft\Windows\CurrentVersion\Uninstall"),
    ] {
        if let Ok(list) = root.open_subkey(key) {
            for id in list.enum_keys().flatten() {
                let Ok(entry) = list.open_subkey(&id) else { continue };
                let name: String = entry.get_value("DisplayName").unwrap_or_default();
                if name.to_lowercase().contains("victoria") {
                    places.push(entry.get_value::<String, _>("InstallLocation").unwrap_or_default().trim_matches('"').into());
                }
            }
        }
    }
    for drive in 'C'..='Z' {
        for usual in [
            r"Program Files (x86)\Steam", r"Program Files\Steam", "Steam", "SteamLibrary", r"Games\Steam", r"Games\SteamLibrary", "GOG Games", "Games",
            r"Program Files (x86)\GOG Galaxy\Games", r"Program Files (x86)\Paradox Interactive", "Paradox Interactive", r"Program Files (x86)",
        ] {
            places.push(PathBuf::from(format!("{drive}:\\{usual}")));
        }
    }
    places.iter().filter(|p| p.components().count() > 1).find_map(|p| {
        let direct = [p.clone(), p.join("steamapps").join("common").join("Victoria 2"), p.join("Victoria 2"), p.join("Victoria II"), p.join("Victoria II Complete")];
        direct.into_iter().find(|f| is_game(f))
    })
}
#[cfg(not(windows))]
pub fn game() -> Option<PathBuf> {
    None
}

#[cfg(test)]
mod tests {
    #[test]
    fn steam_libraries() {
        let text = "\"libraryfolders\"\n{\n\t\"0\"\n\t{\n\t\t\"path\"\t\t\"C:\\\\Program Files (x86)\\\\Steam\"\n\t\t\"label\"\t\t\"\"\n\t}\n\t\"1\"\n\t{\n\t\t\"path\"\t\t\"D:\\\\SteamLibrary\"\n";
        let found = super::libraries(text);
        assert_eq!(found, [r"C:\Program Files (x86)\Steam", r"D:\SteamLibrary"].map(std::path::PathBuf::from));
    }
}
