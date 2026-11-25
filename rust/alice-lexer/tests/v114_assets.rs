//! Regression counts from the unchanged Project Alice v1.1.4 C++ tokenizer.
//! Exact token-by-token parity is also covered by rust/tools/check_lexer_parity.py.

use alice_lexer::tokenize;

#[test]
fn original_gui_has_expected_token_count() {
    let file = include_bytes!("../../../assets/alice.gui");
    assert_eq!(tokenize(file).len(), 17_181);
}

#[test]
fn original_gfx_has_expected_token_count() {
    let file = include_bytes!("../../../assets/alice.gfx");
    assert_eq!(tokenize(file).len(), 1_396);
}

#[test]
fn original_generated_parser_input_has_expected_token_count() {
    let file = include_bytes!("../../../src/parsing/parser_defs.txt");
    assert_eq!(tokenize(file).len(), 3_805);
}
