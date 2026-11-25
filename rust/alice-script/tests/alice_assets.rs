use alice_script::{parse_bytes, Value};

#[test]
fn original_gui_parses_as_nested_script() {
    let src = include_bytes!("../../../assets/alice.gui");
    let doc = parse_bytes(src);
    assert!(
        doc.issues.is_empty(),
        "{:?}",
        doc.issues.iter().take(8).collect::<Vec<_>>()
    );
    assert!(!doc.entries.is_empty());
    // Regression snapshot for the bundled v1.1.4 asset under the documented
    // four-form Rust grammar.  Lexer token parity is checked separately
    // against the original C++ scanner.
    assert_eq!(doc.entries.len(), 6_537);
    assert_eq!(doc.group_count(), 1_826);
    let top = doc
        .children_of(None)
        .next()
        .expect("original GUI contains root items")
        .1;
    assert_eq!(
        top.key.expect("expected top-level association").bytes(src),
        b"guiTypes"
    );
    assert!(matches!(top.value, Value::Group { close: Some(_), .. }));
}

#[test]
fn original_gfx_parses_as_nested_script() {
    let src = include_bytes!("../../../assets/alice.gfx");
    let doc = parse_bytes(src);
    assert!(
        doc.issues.is_empty(),
        "{:?}",
        doc.issues.iter().take(8).collect::<Vec<_>>()
    );
    assert!(!doc.entries.is_empty());
    assert_eq!(doc.entries.len(), 437);
    assert_eq!(doc.group_count(), 109);
}
