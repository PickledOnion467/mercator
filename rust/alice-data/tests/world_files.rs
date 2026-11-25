use alice_data::{load_country_tags, load_province_history, validate_world_root, Date, Tag};
use std::path::Path;

const COUNTRIES: &[u8] = include_bytes!("fixtures/vic2-mini/common/countries.txt");
const PROVINCE: &[u8] =
    include_bytes!("fixtures/vic2-mini/history/provinces/Europe/1 - Sample Albion.txt");

#[test]
fn synthetic_countries_are_typed() {
    let parsed = load_country_tags(COUNTRIES);
    assert!(!parsed.has_errors(), "{:?}", parsed.diagnostics);
    assert_eq!(parsed.value.definitions.len(), 3);
    assert_eq!(
        parsed.value.definitions[&Tag(*b"PRU")].country_file,
        b"countries/Prussia.txt"
    );
}

#[test]
fn dated_province_states_are_distinct() {
    let initial = load_province_history(PROVINCE, Date::START_1836);
    assert!(!initial.has_errors(), "{:?}", initial.diagnostics);
    assert_eq!(initial.value.owner, Some(Tag(*b"ENG")));
    assert_eq!(initial.value.skipped_future_blocks, 1);
    let later = load_province_history(
        PROVINCE,
        Date {
            year: 1841,
            month: 1,
            day: 1,
        },
    );
    assert!(!later.has_errors(), "{:?}", later.diagnostics);
    assert_eq!(later.value.owner, Some(Tag(*b"FRA")));
    assert!(!later.value.cores.contains(&Tag(*b"ENG")));
    assert!(later.value.cores.contains(&Tag(*b"FRA")));
}

#[test]
fn world_scan_cross_checks_tags_in_synthetic_fixture() {
    let root = Path::new(env!("CARGO_MANIFEST_DIR")).join("tests/fixtures/vic2-mini");
    let report =
        validate_world_root(&root, Date::START_1836).expect("synthetic fixture should be readable");
    assert_eq!(report.country_count, 3);
    assert_eq!(report.province_file_count, 2);
    assert_eq!(report.province_ids.len(), 2);
    assert_eq!(report.error_count(), 0, "{:?}", report.diagnostics);
}
