use alice_script::{parse_bytes, Value};
use std::{env, fs, process};

fn main() {
    let mut args = env::args_os();
    let _binary = args.next();
    let Some(filename) = args.next() else {
        eprintln!("Usage: alice-script-inspect <script-file>");
        process::exit(2);
    };
    if args.next().is_some() {
        eprintln!("Expected exactly one script file");
        process::exit(2);
    }
    let bytes = match fs::read(&filename) {
        Ok(bytes) => bytes,
        Err(err) => {
            eprintln!("Cannot read {:?}: {err}", filename);
            process::exit(2);
        }
    };
    let doc = parse_bytes(&bytes);
    let mut associations = 0;
    let mut free_values = 0;
    let mut free_groups = 0;
    let mut groups = 0;
    for entry in &doc.entries {
        if entry.key.is_some() {
            associations += 1;
        } else if entry.is_group() {
            free_groups += 1;
        } else {
            free_values += 1;
        }
        if matches!(entry.value, Value::Group { .. }) {
            groups += 1;
        }
    }
    println!("File: {:?}", filename);
    println!("Bytes: {}", bytes.len());
    println!("Entries: {}", doc.entries.len());
    println!("  Associations: {associations}");
    println!("  Free values: {free_values}");
    println!("  Free groups: {free_groups}");
    println!("  Groups (total): {groups}");
    println!("Diagnostics: {}", doc.issues.len());
    for problem in doc.issues.iter().take(20) {
        eprintln!(
            "  {:?} on line {} (byte {})",
            problem.kind, problem.line, problem.byte_offset
        );
    }
    if doc.issues.len() > 20 {
        eprintln!("  ...and {} more diagnostics", doc.issues.len() - 20);
    }
    if !doc.issues.is_empty() {
        process::exit(1);
    }
}
