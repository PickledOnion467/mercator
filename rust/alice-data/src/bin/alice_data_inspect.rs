//! Run with: cargo run --manifest-path rust/alice-data/Cargo.toml --bin alice-data-inspect -- ...
use alice_data::{
    display_bytes, load_country_tags, load_province_history, validate_world_root, Date, Diagnostic,
    Severity,
};
use std::env;
use std::fs;
use std::path::{Path, PathBuf};

fn usage() -> &'static str {
    "Usage:\n\
      alice-data-inspect countries <path-to-common/countries.txt>\n\
      alice-data-inspect province <path-to-province-history.txt> [YYYY.M.D]\n\
      alice-data-inspect validate <Victoria-II-root> [YYYY.M.D]\n\
      Default snapshot date: 1836.1.1\n\
      Use original Victoria II data for local testing only; do not redistribute it."
}

fn parse_date(arg: Option<&String>) -> Result<Date, String> {
    match arg {
        None => Ok(Date::START_1836),
        Some(text) => Date::parse(text.as_bytes())
            .ok_or_else(|| format!("invalid date {text}; expected YYYY.M.D")),
    }
}

fn print_diagnostic(path: &Path, issue: &Diagnostic) {
    let severity = if issue.severity == Severity::Error {
        "ERROR"
    } else {
        "WARNING"
    };
    eprintln!(
        "{severity}: {}:{}: {}",
        path.display(),
        issue.line,
        issue.message
    );
}

fn inspect_countries(path: PathBuf) -> Result<(), String> {
    let bytes = fs::read(&path).map_err(|e| format!("{}: {e}", path.display()))?;
    let loaded = load_country_tags(&bytes);
    println!("Country definitions: {}", loaded.value.definitions.len());
    for definition in loaded.value.definitions.values().take(12) {
        println!(
            "  {} => {}",
            definition.tag,
            display_bytes(&definition.country_file)
        );
    }
    if loaded.value.definitions.len() > 12 {
        println!("  ...");
    }
    for issue in &loaded.diagnostics {
        print_diagnostic(&path, issue);
    }
    if loaded.has_errors() {
        return Err("country file contains errors".to_string());
    }
    Ok(())
}

fn inspect_province(path: PathBuf, date: Date) -> Result<(), String> {
    let bytes = fs::read(&path).map_err(|e| format!("{}: {e}", path.display()))?;
    let loaded = load_province_history(&bytes, date);
    let h = &loaded.value;
    println!("Province history: {}", path.display());
    println!("Snapshot: {date}");
    println!(
        "Owner: {}",
        h.owner.map_or("(none)".to_string(), |t| t.to_string())
    );
    println!(
        "Controller: {}",
        h.controller.map_or("(none)".to_string(), |t| t.to_string())
    );
    println!(
        "Cores: {}",
        h.cores
            .iter()
            .map(ToString::to_string)
            .collect::<Vec<_>>()
            .join(", ")
    );
    println!(
        "Trade goods: {}",
        h.trade_goods
            .as_deref()
            .map_or("(none)".to_string(), display_bytes)
    );
    println!(
        "Terrain: {}",
        h.terrain
            .as_deref()
            .map_or("(none)".to_string(), display_bytes)
    );
    println!("Life rating: {:?}", h.life_rating);
    println!("Colonial: {:?}; Is slave: {:?}", h.colonial, h.is_slave);
    println!(
        "Buildings: {:?}",
        h.buildings
            .iter()
            .map(|(k, v)| (display_bytes(k), v))
            .collect::<Vec<_>>()
    );
    println!(
        "Date blocks: {} applied, {} skipped",
        h.applied_date_blocks, h.skipped_future_blocks
    );
    println!("Unsupported fields/groups: {}", h.unsupported_fields);
    for issue in &loaded.diagnostics {
        print_diagnostic(&path, issue);
    }
    if loaded.has_errors() {
        return Err("province history contains errors".to_string());
    }
    Ok(())
}

fn validate(root: PathBuf, date: Date) -> Result<(), String> {
    let report =
        validate_world_root(&root, date).map_err(|e| format!("{}: {e}", root.display()))?;
    println!("Victoria II data root: {}", root.display());
    println!("Snapshot: {date}");
    println!("Country tags: {}", report.country_count);
    println!("Province history files: {}", report.province_file_count);
    println!("Distinct province IDs: {}", report.province_ids.len());
    println!(
        "Date blocks: {} applied, {} skipped",
        report.applied_dated_blocks, report.skipped_dated_blocks
    );
    println!("Unsupported fields/groups: {}", report.unsupported_fields);
    println!(
        "Diagnostics: {} errors, {} warnings",
        report.error_count(),
        report.warning_count()
    );
    for (path, diagnostic) in report.diagnostics.iter().take(30) {
        print_diagnostic(path, diagnostic);
    }
    if report.diagnostics.len() > 30 {
        eprintln!(
            "... {} additional diagnostics omitted",
            report.diagnostics.len() - 30
        );
    }
    if report.error_count() > 0 {
        return Err("data validation failed".to_string());
    }
    Ok(())
}

fn run() -> Result<(), String> {
    let args: Vec<String> = env::args().skip(1).collect();
    match args.as_slice() {
        [command, filename] if command == "countries" => {
            inspect_countries(PathBuf::from(filename.as_str()))
        }
        [command, filename] if command == "province" => {
            inspect_province(PathBuf::from(filename.as_str()), Date::START_1836)
        }
        [command, filename, date] if command == "province" => {
            inspect_province(PathBuf::from(filename.as_str()), parse_date(Some(date))?)
        }
        [command, directory] if command == "validate" => {
            validate(PathBuf::from(directory.as_str()), Date::START_1836)
        }
        [command, directory, date] if command == "validate" => {
            validate(PathBuf::from(directory.as_str()), parse_date(Some(date))?)
        }
        _ => Err(usage().to_string()),
    }
}

fn main() {
    if let Err(e) = run() {
        eprintln!("{e}");
        std::process::exit(1);
    }
}
