use alice_lexer::tokenize;
use std::{env, fs, process};

fn main() {
    let Some(path) = env::args_os().nth(1) else {
        eprintln!("Usage: alice-lex-dump <file>");
        process::exit(2);
    };
    let bytes = match fs::read(path) {
        Ok(bytes) => bytes,
        Err(err) => {
            eprintln!("Failed to read file: {err}");
            process::exit(1);
        }
    };
    for tok in tokenize(&bytes) {
        // Strict machine-readable output for comparing the native and Rust lexers.
        println!(
            "{}\t{}\t{}\t{}",
            tok.kind as u32, tok.line, tok.start, tok.length
        );
    }
}
