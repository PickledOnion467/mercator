//! Country-registry FFI for the v1.1.4 scenario loader.
//!
//! ABI v1 remains a read-only tag audit. ABI v2 additionally streams parsed
//! `countries.txt` entries back to a C++ callback. The callback owns the game
//! state and uses the native `national_identity_file` sink, so no Rust-owned
//! allocation crosses the boundary or outlives the call.

use alice_data::{
    load_country_definition, load_country_history, load_country_tags, load_oob_file,
    load_pop_history, load_province_history, CountryDefinitionCommand, Date, Severity, Tag,
};
use std::ffi::c_void;

pub const ABI_VERSION: u32 = 1;
pub const FNV_OFFSET: u64 = 14_695_981_039_346_656_037;
pub const FNV_PRIME: u64 = 1_099_511_628_211;

#[repr(C)]
#[derive(Clone, Copy, Debug, Default, Eq, PartialEq)]
pub struct AliceCountryAuditSummary {
    pub abi_version: u32,
    pub country_count: u32,
    pub error_count: u32,
    pub warning_count: u32,
    pub tags_fnv1a64: u64,
}

pub const COUNTRY_REGISTRY_ABI_VERSION: u32 = 2;

/// Summary for the streaming country-registry ABI. `entry_count` is source
/// ordered and includes duplicate/reserved entries passed to the callback;
/// `country_count` is the unique valid tag count used by the audit API.
#[repr(C)]
#[derive(Clone, Copy, Debug, Default, Eq, PartialEq)]
pub struct AliceCountryRegistrySummaryV2 {
    pub abi_version: u32,
    pub entry_count: u32,
    pub country_count: u32,
    pub error_count: u32,
    pub warning_count: u32,
}

/// C++ receives borrowed pointers that remain valid only for the duration of
/// the callback. Returning non-zero stops iteration and makes the FFI call
/// return `-2` after writing the partial summary.
pub type AliceCountryRegistryVisitorV2 = unsafe extern "C" fn(
    context: *mut c_void,
    tag: *const u8,
    tag_len: usize,
    country_file: *const u8,
    country_file_len: usize,
    line: i32,
) -> i32;

/// Versioned stream for one already-resolved `common/countries/*.txt` file.
/// The C++ side owns state mutation and invokes the established native sinks;
/// Rust owns outer-country-file tokenisation and source ordering.
pub const COUNTRY_DEFINITION_ABI_VERSION: u32 = 1;

pub const COUNTRY_DEFINITION_COLOR: u32 = 1;
pub const COUNTRY_DEFINITION_GOVERNMENT_COLOR: u32 = 2;
pub const COUNTRY_DEFINITION_TEMPLATE: u32 = 3;
pub const COUNTRY_DEFINITION_PARTY: u32 = 4;
pub const COUNTRY_DEFINITION_UNIT_NAMES: u32 = 5;
pub const COUNTRY_DEFINITION_GRAPHICAL_CULTURE: u32 = 6;

#[repr(C)]
#[derive(Clone, Copy, Debug, Default, Eq, PartialEq)]
pub struct AliceCountryDefinitionSummaryV1 {
    pub abi_version: u32,
    pub command_count: u32,
    pub error_count: u32,
    pub warning_count: u32,
}

/// Read-only country-history audit. This deliberately exposes only fields
/// that can be compared without moving any world-state ownership across the
/// ABI boundary; C++ remains the authoritative parser and applier.
pub const COUNTRY_HISTORY_AUDIT_ABI_VERSION: u32 = 1;

#[repr(C)]
#[derive(Clone, Copy, Debug, Default, Eq, PartialEq)]
pub struct AliceCountryHistoryAuditSummaryV1 {
    pub abi_version: u32,
    pub applied_date_blocks: u32,
    pub skipped_future_blocks: u32,
    pub unsupported_fields: u32,
    pub error_count: u32,
    pub warning_count: u32,
}

/// Versioned country-history visitor. Rust selects active dated blocks and
/// streams the exact original source statement for every selected field/group;
/// C++ applies it through its established per-statement parser callbacks.
pub const COUNTRY_HISTORY_VISIT_ABI_VERSION: u32 = 1;

#[repr(C)]
#[derive(Clone, Copy, Debug, Default, Eq, PartialEq)]
pub struct AliceCountryHistoryVisitSummaryV1 {
    pub abi_version: u32,
    pub event_count: u32,
    pub applied_date_blocks: u32,
    pub skipped_future_blocks: u32,
    pub unsupported_fields: u32,
    pub error_count: u32,
    pub warning_count: u32,
}

pub type AliceCountryHistoryVisitorV1 = unsafe extern "C" fn(
    context: *mut c_void,
    source: *const u8,
    source_len: usize,
    line: i32,
    in_dated_block: u8,
) -> i32;

/// Versioned province-history visitor. Rust selects active dated blocks while
/// C++ keeps the established province-history world-state callbacks.
pub const PROVINCE_HISTORY_VISIT_ABI_VERSION: u32 = 1;

#[repr(C)]
#[derive(Clone, Copy, Debug, Default, Eq, PartialEq)]
pub struct AliceProvinceHistoryVisitSummaryV1 {
    pub abi_version: u32,
    pub event_count: u32,
    pub applied_date_blocks: u32,
    pub skipped_future_blocks: u32,
    pub unsupported_fields: u32,
    pub error_count: u32,
    pub warning_count: u32,
}

pub type AliceProvinceHistoryVisitorV1 = AliceCountryHistoryVisitorV1;

/// Versioned population-history visitor. Population date selection happens at
/// the directory level in C++; Rust owns only source-ordered parsing of one
/// text file and streams complete native statements back for application.
pub const POP_HISTORY_VISIT_ABI_VERSION: u32 = 1;

#[repr(C)]
#[derive(Clone, Copy, Debug, Default, Eq, PartialEq)]
pub struct AlicePopHistoryVisitSummaryV1 {
    pub abi_version: u32,
    pub event_count: u32,
    pub error_count: u32,
    pub warning_count: u32,
}

pub type AlicePopHistoryVisitorV1 = unsafe extern "C" fn(
    context: *mut c_void,
    source: *const u8,
    source_len: usize,
    line: i32,
) -> i32;

pub const OOB_FILE_VISIT_ABI_VERSION: u32 = 1;

#[repr(C)]
#[derive(Clone, Copy, Debug, Default, Eq, PartialEq)]
pub struct AliceOobFileVisitSummaryV1 {
    pub abi_version: u32,
    pub event_count: u32,
    pub error_count: u32,
    pub warning_count: u32,
}

pub type AliceOobFileVisitorV1 = AlicePopHistoryVisitorV1;

/// `key` is the government name or unit type where applicable. `value` is
/// the template path, full party group, or full unit-name group. `colour` is
/// used only by colour commands. Pointers are borrowed for the callback only.
pub type AliceCountryDefinitionVisitorV1 = unsafe extern "C" fn(
    context: *mut c_void,
    kind: u32,
    key: *const u8,
    key_len: usize,
    value: *const u8,
    value_len: usize,
    colour: u32,
    line: i32,
) -> i32;

/// Hash sorted, *unique*, normalized three-byte country tags. Paths are not
/// included: this checks which tags were registered, not definition contents.
/// C++ compares using its own `map_of_ident_names`, sorted numerically.
pub fn tag_hash(tags: impl IntoIterator<Item = Tag>) -> u64 {
    let mut hash = FNV_OFFSET;
    for tag in tags {
        for byte in tag.0 {
            hash ^= u64::from(byte);
            hash = hash.wrapping_mul(FNV_PRIME);
        }
    }
    hash
}

fn summarize(input: &[u8]) -> AliceCountryAuditSummary {
    let parsed = load_country_tags(input);
    let country_count = u32::try_from(parsed.value.definitions.len()).unwrap_or(u32::MAX);
    let mut error_count: u32 = 0;
    let mut warning_count: u32 = 0;
    for issue in parsed.diagnostics {
        match issue.severity {
            Severity::Error => error_count = error_count.saturating_add(1),
            Severity::Warning => warning_count = warning_count.saturating_add(1),
        }
    }
    let tags_fnv1a64 = tag_hash(parsed.value.definitions.keys().copied());
    AliceCountryAuditSummary {
        abi_version: ABI_VERSION,
        country_count,
        error_count,
        warning_count,
        tags_fnv1a64,
    }
}

fn summarize_registry(
    input: &[u8],
) -> (
    alice_data::Loaded<alice_data::CountryRegistry>,
    AliceCountryRegistrySummaryV2,
) {
    let parsed = load_country_tags(input);
    let mut error_count: u32 = 0;
    let mut warning_count: u32 = 0;
    for issue in &parsed.diagnostics {
        match issue.severity {
            Severity::Error => error_count = error_count.saturating_add(1),
            Severity::Warning => warning_count = warning_count.saturating_add(1),
        }
    }
    let summary = AliceCountryRegistrySummaryV2 {
        abi_version: COUNTRY_REGISTRY_ABI_VERSION,
        entry_count: u32::try_from(parsed.value.entries.len()).unwrap_or(u32::MAX),
        country_count: u32::try_from(parsed.value.definitions.len()).unwrap_or(u32::MAX),
        error_count,
        warning_count,
    };
    (parsed, summary)
}

fn summarize_country_definition(
    input: &[u8],
) -> (
    alice_data::Loaded<alice_data::CountryDefinitionFile>,
    AliceCountryDefinitionSummaryV1,
) {
    let parsed = load_country_definition(input);
    let mut error_count: u32 = 0;
    let mut warning_count: u32 = 0;
    for issue in &parsed.diagnostics {
        match issue.severity {
            Severity::Error => error_count = error_count.saturating_add(1),
            Severity::Warning => warning_count = warning_count.saturating_add(1),
        }
    }
    let summary = AliceCountryDefinitionSummaryV1 {
        abi_version: COUNTRY_DEFINITION_ABI_VERSION,
        command_count: u32::try_from(parsed.value.commands.len()).unwrap_or(u32::MAX),
        error_count,
        warning_count,
    };
    (parsed, summary)
}

fn summarize_country_history(input: &[u8], as_of: Date) -> AliceCountryHistoryAuditSummaryV1 {
    let parsed = load_country_history(input, as_of);
    let mut error_count = 0u32;
    let mut warning_count = 0u32;
    for issue in parsed.diagnostics {
        match issue.severity {
            Severity::Error => error_count = error_count.saturating_add(1),
            Severity::Warning => warning_count = warning_count.saturating_add(1),
        }
    }
    AliceCountryHistoryAuditSummaryV1 {
        abi_version: COUNTRY_HISTORY_AUDIT_ABI_VERSION,
        applied_date_blocks: u32::try_from(parsed.value.applied_date_blocks).unwrap_or(u32::MAX),
        skipped_future_blocks: u32::try_from(parsed.value.skipped_future_blocks)
            .unwrap_or(u32::MAX),
        unsupported_fields: u32::try_from(parsed.value.unsupported_fields).unwrap_or(u32::MAX),
        error_count,
        warning_count,
    }
}

fn summarize_country_history_visit(
    input: &[u8],
    as_of: Date,
) -> (
    alice_data::Loaded<alice_data::CountryHistory>,
    AliceCountryHistoryVisitSummaryV1,
) {
    let parsed = load_country_history(input, as_of);
    let mut error_count = 0u32;
    let mut warning_count = 0u32;
    for issue in &parsed.diagnostics {
        match issue.severity {
            Severity::Error => error_count = error_count.saturating_add(1),
            Severity::Warning => warning_count = warning_count.saturating_add(1),
        }
    }
    let summary = AliceCountryHistoryVisitSummaryV1 {
        abi_version: COUNTRY_HISTORY_VISIT_ABI_VERSION,
        event_count: u32::try_from(parsed.value.events.len()).unwrap_or(u32::MAX),
        applied_date_blocks: u32::try_from(parsed.value.applied_date_blocks).unwrap_or(u32::MAX),
        skipped_future_blocks: u32::try_from(parsed.value.skipped_future_blocks)
            .unwrap_or(u32::MAX),
        unsupported_fields: u32::try_from(parsed.value.unsupported_fields).unwrap_or(u32::MAX),
        error_count,
        warning_count,
    };
    (parsed, summary)
}

fn summarize_province_history_visit(
    input: &[u8],
    as_of: Date,
) -> (
    alice_data::Loaded<alice_data::ProvinceHistory>,
    AliceProvinceHistoryVisitSummaryV1,
) {
    let parsed = load_province_history(input, as_of);
    let mut error_count = 0u32;
    let mut warning_count = 0u32;
    for issue in &parsed.diagnostics {
        match issue.severity {
            Severity::Error => error_count = error_count.saturating_add(1),
            Severity::Warning => warning_count = warning_count.saturating_add(1),
        }
    }
    let summary = AliceProvinceHistoryVisitSummaryV1 {
        abi_version: PROVINCE_HISTORY_VISIT_ABI_VERSION,
        event_count: u32::try_from(parsed.value.events.len()).unwrap_or(u32::MAX),
        applied_date_blocks: u32::try_from(parsed.value.applied_date_blocks).unwrap_or(u32::MAX),
        skipped_future_blocks: u32::try_from(parsed.value.skipped_future_blocks)
            .unwrap_or(u32::MAX),
        unsupported_fields: u32::try_from(parsed.value.unsupported_fields).unwrap_or(u32::MAX),
        error_count,
        warning_count,
    };
    (parsed, summary)
}

fn summarize_pop_history_visit(
    input: &[u8],
) -> (
    alice_data::Loaded<alice_data::PopHistory>,
    AlicePopHistoryVisitSummaryV1,
) {
    let parsed = load_pop_history(input);
    let mut error_count = 0u32;
    let mut warning_count = 0u32;
    for issue in &parsed.diagnostics {
        match issue.severity {
            Severity::Error => error_count = error_count.saturating_add(1),
            Severity::Warning => warning_count = warning_count.saturating_add(1),
        }
    }
    let summary = AlicePopHistoryVisitSummaryV1 {
        abi_version: POP_HISTORY_VISIT_ABI_VERSION,
        event_count: u32::try_from(parsed.value.events.len()).unwrap_or(u32::MAX),
        error_count,
        warning_count,
    };
    (parsed, summary)
}

fn summarize_oob_file_visit(
    input: &[u8],
) -> (
    alice_data::Loaded<alice_data::OobFile>,
    AliceOobFileVisitSummaryV1,
) {
    let parsed = load_oob_file(input);
    let mut error_count = 0u32;
    let mut warning_count = 0u32;
    for issue in &parsed.diagnostics {
        match issue.severity {
            Severity::Error => error_count = error_count.saturating_add(1),
            Severity::Warning => warning_count = warning_count.saturating_add(1),
        }
    }
    let summary = AliceOobFileVisitSummaryV1 {
        abi_version: OOB_FILE_VISIT_ABI_VERSION,
        event_count: u32::try_from(parsed.value.events.len()).unwrap_or(u32::MAX),
        error_count,
        warning_count,
    };
    (parsed, summary)
}

/// Parse country tags and write a fixed-size C ABI summary.
/// Returns 0 on success, -1 if a pointer/length is invalid.
///
/// # Safety
/// If `input_len > 0`, `input` must address a readable allocation of at least
/// `input_len` bytes, stable for this call. `out` must be a valid, properly
/// aligned pointer to writable `AliceCountryAuditSummary` storage, and must
/// not alias the input. No pointers are retained across calls.
#[no_mangle]
pub unsafe extern "C" fn alice_country_audit_v1(
    input: *const u8,
    input_len: usize,
    out: *mut AliceCountryAuditSummary,
) -> i32 {
    if out.is_null() || (input.is_null() && input_len != 0) || input_len > isize::MAX as usize {
        return -1;
    }
    let data = if input_len == 0 {
        &[][..]
    } else {
        // SAFETY: the caller promises an appropriately sized live allocation.
        unsafe { std::slice::from_raw_parts(input, input_len) }
    };
    let result = summarize(data);
    // SAFETY: the caller promises writable, correctly aligned, non-aliased storage.
    unsafe { out.write(result) };
    0
}

/// Audit country-history date selection without mutating scenario state.
/// Returns zero on success and -1 for invalid pointers, length, or date.
///
/// # Safety
/// `input` must identify `input_len` readable bytes when non-null and nonzero;
/// `out` must be writable, aligned, and non-aliased for the duration of call.
#[no_mangle]
pub unsafe extern "C" fn alice_country_history_audit_v1(
    input: *const u8,
    input_len: usize,
    year: u16,
    month: u8,
    day: u8,
    out: *mut AliceCountryHistoryAuditSummaryV1,
) -> i32 {
    if out.is_null() || (input.is_null() && input_len != 0) || input_len > isize::MAX as usize {
        return -1;
    }
    let Some(as_of) = Date::parse(format!("{year}.{month}.{day}").as_bytes()) else {
        return -1;
    };
    let data = if input_len == 0 {
        &[][..]
    } else {
        unsafe { std::slice::from_raw_parts(input, input_len) }
    };
    unsafe { out.write(summarize_country_history(data, as_of)) };
    0
}

/// Stream the source-ordered country-history statements that are active at
/// `year.month.day`. Future date groups are omitted by Rust. The visitor owns
/// neither the input nor any event slice and must not retain either pointer.
/// Returns -1 for invalid inputs, -2 if the visitor rejects an event.
///
/// # Safety
/// `input` must identify `input_len` readable bytes when non-null and
/// non-empty. `visitor` must accept only borrowed event slices and must not
/// retain their pointers. `out` must be valid, aligned writable storage that
/// does not alias `input` for this call.
#[no_mangle]
pub unsafe extern "C" fn alice_country_history_visit_v1(
    input: *const u8,
    input_len: usize,
    year: u16,
    month: u8,
    day: u8,
    visitor: Option<AliceCountryHistoryVisitorV1>,
    context: *mut c_void,
    out: *mut AliceCountryHistoryVisitSummaryV1,
) -> i32 {
    if out.is_null()
        || visitor.is_none()
        || (input.is_null() && input_len != 0)
        || input_len > isize::MAX as usize
    {
        return -1;
    }
    let Some(as_of) = Date::parse(format!("{year}.{month}.{day}").as_bytes()) else {
        return -1;
    };
    let data = if input_len == 0 {
        &[][..]
    } else {
        unsafe { std::slice::from_raw_parts(input, input_len) }
    };
    let (parsed, summary) = summarize_country_history_visit(data, as_of);
    unsafe { out.write(summary) };
    let visitor = visitor.expect("checked above");
    for event in parsed.value.events {
        let status = unsafe {
            visitor(
                context,
                event.source.as_ptr(),
                event.source.len(),
                event.line,
                u8::from(event.in_dated_block),
            )
        };
        if status != 0 {
            return -2;
        }
    }
    0
}

/// Stream source-ordered province-history statements active at `year.month.day`.
///
/// # Safety
/// `input` must identify `input_len` readable bytes when non-null and
/// non-empty. `visitor` may borrow event slices only for the callback duration;
/// `out` must be aligned, writable, and non-aliased for the call.
#[no_mangle]
pub unsafe extern "C" fn alice_province_history_visit_v1(
    input: *const u8,
    input_len: usize,
    year: u16,
    month: u8,
    day: u8,
    visitor: Option<AliceProvinceHistoryVisitorV1>,
    context: *mut c_void,
    out: *mut AliceProvinceHistoryVisitSummaryV1,
) -> i32 {
    if out.is_null()
        || visitor.is_none()
        || (input.is_null() && input_len != 0)
        || input_len > isize::MAX as usize
    {
        return -1;
    }
    let Some(as_of) = Date::parse(format!("{year}.{month}.{day}").as_bytes()) else {
        return -1;
    };
    let data = if input_len == 0 {
        &[][..]
    } else {
        unsafe { std::slice::from_raw_parts(input, input_len) }
    };
    let (parsed, summary) = summarize_province_history_visit(data, as_of);
    unsafe { out.write(summary) };
    let visitor = visitor.expect("checked above");
    for event in parsed.value.events {
        let status = unsafe {
            visitor(
                context,
                event.source.as_ptr(),
                event.source.len(),
                event.line,
                u8::from(event.in_dated_block),
            )
        };
        if status != 0 {
            return -2;
        }
    }
    0
}

/// Stream complete top-level population-history statements in source order.
/// Directory-level date selection remains in the native scenario loader.
///
/// # Safety
/// `input` must identify `input_len` readable bytes when non-null and
/// non-empty. `visitor` may borrow event slices only for the callback duration;
/// `out` must be aligned, writable, and non-aliased for the call.
#[no_mangle]
pub unsafe extern "C" fn alice_pop_history_visit_v1(
    input: *const u8,
    input_len: usize,
    visitor: Option<AlicePopHistoryVisitorV1>,
    context: *mut c_void,
    out: *mut AlicePopHistoryVisitSummaryV1,
) -> i32 {
    if out.is_null()
        || visitor.is_none()
        || (input.is_null() && input_len != 0)
        || input_len > isize::MAX as usize
    {
        return -1;
    }
    let data = if input_len == 0 {
        &[][..]
    } else {
        unsafe { std::slice::from_raw_parts(input, input_len) }
    };
    let (parsed, summary) = summarize_pop_history_visit(data);
    unsafe { out.write(summary) };
    let visitor = visitor.expect("checked above");
    for event in parsed.value.events {
        let status = unsafe {
            visitor(
                context,
                event.source.as_ptr(),
                event.source.len(),
                event.line,
            )
        };
        if status != 0 {
            return -2;
        }
    }
    0
}

/// Stream complete top-level OOB statements in source order.
///
/// # Safety
/// `input` must identify `input_len` readable bytes when non-null and
/// non-empty. `visitor` may borrow event slices only for the callback duration;
/// `out` must be aligned, writable, and non-aliased for the call.
#[no_mangle]
pub unsafe extern "C" fn alice_oob_file_visit_v1(
    input: *const u8,
    input_len: usize,
    visitor: Option<AliceOobFileVisitorV1>,
    context: *mut c_void,
    out: *mut AliceOobFileVisitSummaryV1,
) -> i32 {
    if out.is_null()
        || visitor.is_none()
        || (input.is_null() && input_len != 0)
        || input_len > isize::MAX as usize
    {
        return -1;
    }
    let data = if input_len == 0 {
        &[][..]
    } else {
        unsafe { std::slice::from_raw_parts(input, input_len) }
    };
    let (parsed, summary) = summarize_oob_file_visit(data);
    unsafe { out.write(summary) };
    let visitor = visitor.expect("checked above");
    for event in parsed.value.events {
        if unsafe {
            visitor(
                context,
                event.source.as_ptr(),
                event.source.len(),
                event.line,
            )
        } != 0
        {
            return -2;
        }
    }
    0
}

/// Stream `countries.txt` entries to C++ for the optional Rust-owned parsing
/// path. Rust parses the registry and owns source ordering; C++ owns state
/// mutation and invokes the established native sink for each entry.
///
/// Returns 0 on success, -1 for an invalid pointer/length/visitor, and -2
/// when the callback rejects an entry. In every case where `out` is valid, it
/// receives a summary before the function returns.
///
/// # Safety
/// If `input_len > 0`, `input` must reference at least `input_len` live bytes.
/// `out` must point to writable, aligned, non-aliased summary storage. The
/// visitor must not retain `tag` or `country_file`; they are borrowed only for
/// that callback invocation. `context` is opaque and owned by the caller.
#[no_mangle]
pub unsafe extern "C" fn alice_country_registry_visit_v2(
    input: *const u8,
    input_len: usize,
    visitor: Option<AliceCountryRegistryVisitorV2>,
    context: *mut c_void,
    out: *mut AliceCountryRegistrySummaryV2,
) -> i32 {
    if out.is_null() || (input.is_null() && input_len != 0) || input_len > isize::MAX as usize {
        return -1;
    }
    let data = if input_len == 0 {
        &[][..]
    } else {
        // SAFETY: guaranteed by the caller contract above.
        unsafe { std::slice::from_raw_parts(input, input_len) }
    };
    let (parsed, summary) = summarize_registry(data);
    // SAFETY: guaranteed by the caller contract above.
    unsafe { out.write(summary) };
    if summary.entry_count != 0 && visitor.is_none() {
        return -1;
    }
    if let Some(visitor) = visitor {
        for entry in &parsed.value.entries {
            // SAFETY: visitor was supplied by the C++ caller. The two slices
            // are live for this call and are never retained by Rust.
            let status = unsafe {
                visitor(
                    context,
                    entry.tag.as_ptr(),
                    entry.tag.len(),
                    entry.country_file.as_ptr(),
                    entry.country_file.len(),
                    entry.line,
                )
            };
            if status != 0 {
                return -2;
            }
        }
    }
    0
}

/// Stream outer `common/countries/*.txt` commands to the native C++ state
/// sink. Template recursion and party trigger compilation remain deliberately
/// native at this bridge boundary; their complete source groups are passed
/// through unchanged for the native helpers to parse.
///
/// Returns 0 on success, -1 for invalid pointers or a required missing
/// visitor, and -2 when the visitor rejects a command. `out` receives a
/// summary whenever it is valid.
///
/// # Safety
/// `input` is a readable `input_len` byte buffer when non-empty. `out` is a
/// writable, aligned, non-aliased summary. The visitor must not retain any
/// callback slice pointer after its invocation.
#[no_mangle]
pub unsafe extern "C" fn alice_country_definition_visit_v1(
    input: *const u8,
    input_len: usize,
    visitor: Option<AliceCountryDefinitionVisitorV1>,
    context: *mut c_void,
    out: *mut AliceCountryDefinitionSummaryV1,
) -> i32 {
    if out.is_null() || (input.is_null() && input_len != 0) || input_len > isize::MAX as usize {
        return -1;
    }
    let data = if input_len == 0 {
        &[][..]
    } else {
        // SAFETY: guaranteed by the caller contract above.
        unsafe { std::slice::from_raw_parts(input, input_len) }
    };
    let (parsed, summary) = summarize_country_definition(data);
    // SAFETY: guaranteed by the caller contract above.
    unsafe { out.write(summary) };
    if summary.command_count != 0 && visitor.is_none() {
        return -1;
    }
    let Some(visitor) = visitor else {
        return 0;
    };

    for command in &parsed.value.commands {
        let (kind, key, value, colour, line) = match command {
            CountryDefinitionCommand::Color(value) => (
                COUNTRY_DEFINITION_COLOR,
                &[][..],
                &[][..],
                value.value,
                value.line,
            ),
            CountryDefinitionCommand::GovernmentColor { government, color } => (
                COUNTRY_DEFINITION_GOVERNMENT_COLOR,
                government.as_slice(),
                &[][..],
                color.value,
                color.line,
            ),
            CountryDefinitionCommand::Template { path, line } => (
                COUNTRY_DEFINITION_TEMPLATE,
                &[][..],
                path.as_slice(),
                0,
                *line,
            ),
            CountryDefinitionCommand::Party(party) => (
                COUNTRY_DEFINITION_PARTY,
                &[][..],
                party.source.as_slice(),
                0,
                party.line,
            ),
            CountryDefinitionCommand::UnitNames {
                unit_type,
                source,
                line,
                ..
            } => (
                COUNTRY_DEFINITION_UNIT_NAMES,
                unit_type.as_slice(),
                source.as_slice(),
                0,
                *line,
            ),
            CountryDefinitionCommand::GraphicalCulture { value, line } => (
                COUNTRY_DEFINITION_GRAPHICAL_CULTURE,
                &[][..],
                value.as_slice(),
                0,
                *line,
            ),
        };
        // SAFETY: callback ownership and pointer lifetimes are documented in
        // this function's contract. All slices borrow `parsed` for this call.
        let status = unsafe {
            visitor(
                context,
                kind,
                key.as_ptr(),
                key.len(),
                value.as_ptr(),
                value.len(),
                colour,
                line,
            )
        };
        if status != 0 {
            return -2;
        }
    }
    0
}

#[cfg(test)]
mod tests {
    use super::*;

    const SAMPLE: &[u8] =
        include_bytes!("../../alice-data/tests/fixtures/vic2-mini/common/countries.txt");

    #[test]
    fn ffi_parses_synthetic_fixture() {
        let mut result = AliceCountryAuditSummary::default();
        let status = unsafe { alice_country_audit_v1(SAMPLE.as_ptr(), SAMPLE.len(), &mut result) };
        assert_eq!(status, 0);
        assert_eq!(result.abi_version, 1);
        assert_eq!(result.country_count, 3);
        assert_eq!(result.error_count, 0);
        assert_eq!(result.warning_count, 0);
        assert_eq!(
            result.tags_fnv1a64,
            tag_hash([Tag(*b"ENG"), Tag(*b"FRA"), Tag(*b"PRU")])
        );
    }

    #[test]
    fn invalid_country_is_reported_without_crashing() {
        let data = b"ENG = a.txt\nNOT = fail.txt\nFRA = b.txt\nFRA = c.txt";
        let mut result = AliceCountryAuditSummary::default();
        let status = unsafe { alice_country_audit_v1(data.as_ptr(), data.len(), &mut result) };
        assert_eq!(status, 0);
        assert_eq!(result.country_count, 2);
        assert_eq!(result.error_count, 1);
        assert_eq!(result.warning_count, 1);
    }

    #[test]
    fn empty_input_and_invalid_pointers() {
        let mut result = AliceCountryAuditSummary::default();
        let success = unsafe { alice_country_audit_v1(std::ptr::null(), 0, &mut result) };
        assert_eq!(success, 0);
        assert_eq!(result.country_count, 0);
        assert_eq!(result.tags_fnv1a64, FNV_OFFSET);
        let missing_input = unsafe { alice_country_audit_v1(std::ptr::null(), 1, &mut result) };
        assert_eq!(missing_input, -1);
        let missing_output =
            unsafe { alice_country_audit_v1(SAMPLE.as_ptr(), SAMPLE.len(), std::ptr::null_mut()) };
        assert_eq!(missing_output, -1);
    }

    #[test]
    fn country_history_audit_selects_only_active_dates() {
        let source =
            b"1836.1.1 = { prestige = 1 } 1837.1.1 = { prestige = 2 } party_loyalty = { x = 1 }";
        let mut summary = AliceCountryHistoryAuditSummaryV1::default();
        let status = unsafe {
            alice_country_history_audit_v1(source.as_ptr(), source.len(), 1836, 1, 1, &mut summary)
        };
        assert_eq!(status, 0);
        assert_eq!(summary.abi_version, COUNTRY_HISTORY_AUDIT_ABI_VERSION);
        assert_eq!(summary.applied_date_blocks, 1);
        assert_eq!(summary.skipped_future_blocks, 1);
        assert_eq!(summary.unsupported_fields, 1);
        assert_eq!(summary.error_count, 0);
        assert_eq!(
            unsafe {
                alice_country_history_audit_v1(std::ptr::null(), 1, 1836, 1, 1, &mut summary)
            },
            -1
        );
    }

    #[test]
    fn country_history_visitor_preserves_active_statement_order() {
        type HistoryEvent = (Vec<u8>, i32, u8);

        unsafe extern "C" fn visit(
            context: *mut c_void,
            source: *const u8,
            source_len: usize,
            line: i32,
            in_dated_block: u8,
        ) -> i32 {
            let seen = unsafe { &mut *(context.cast::<Vec<HistoryEvent>>()) };
            let source = unsafe { std::slice::from_raw_parts(source, source_len) }.to_vec();
            seen.push((source, line, in_dated_block));
            0
        }

        let source = b"prestige = 1\n1836.1.2 = { government = monarchy upper_house = { conservative = 1 } }\n1837.1.1 = { prestige = 2 }";
        let mut seen: Vec<HistoryEvent> = Vec::new();
        let mut summary = AliceCountryHistoryVisitSummaryV1::default();
        let status = unsafe {
            alice_country_history_visit_v1(
                source.as_ptr(),
                source.len(),
                1836,
                1,
                2,
                Some(visit),
                (&mut seen as *mut Vec<_>).cast(),
                &mut summary,
            )
        };
        assert_eq!(status, 0);
        assert_eq!(summary.abi_version, COUNTRY_HISTORY_VISIT_ABI_VERSION);
        assert_eq!(summary.event_count, 3);
        assert_eq!(summary.applied_date_blocks, 1);
        assert_eq!(summary.skipped_future_blocks, 1);
        assert_eq!(seen[0], (b"prestige = 1".to_vec(), 1, 0));
        assert_eq!(seen[1], (b"government = monarchy".to_vec(), 2, 1));
        assert_eq!(
            seen[2],
            (b"upper_house = { conservative = 1 }".to_vec(), 2, 1)
        );
    }

    #[test]
    fn province_history_visitor_preserves_active_statement_order() {
        type HistoryEvent = (Vec<u8>, i32, u8);
        unsafe extern "C" fn visit(
            context: *mut c_void,
            source: *const u8,
            source_len: usize,
            line: i32,
            in_dated_block: u8,
        ) -> i32 {
            let seen = unsafe { &mut *(context.cast::<Vec<HistoryEvent>>()) };
            seen.push((
                unsafe { std::slice::from_raw_parts(source, source_len) }.to_vec(),
                line,
                in_dated_block,
            ));
            0
        }
        let source = b"owner = ENG\n1836.1.2 = { controller = FRA state_building = { level = 2 } }\n1837.1.1 = { owner = PRU }";
        let mut seen: Vec<HistoryEvent> = Vec::new();
        let mut summary = AliceProvinceHistoryVisitSummaryV1::default();
        let status = unsafe {
            alice_province_history_visit_v1(
                source.as_ptr(),
                source.len(),
                1836,
                1,
                2,
                Some(visit),
                (&mut seen as *mut Vec<_>).cast(),
                &mut summary,
            )
        };
        assert_eq!(status, 0);
        assert_eq!(summary.abi_version, PROVINCE_HISTORY_VISIT_ABI_VERSION);
        assert_eq!(summary.event_count, 3);
        assert_eq!(summary.applied_date_blocks, 1);
        assert_eq!(summary.skipped_future_blocks, 1);
        assert_eq!(seen[0], (b"owner = ENG".to_vec(), 1, 0));
        assert_eq!(seen[1], (b"controller = FRA".to_vec(), 2, 1));
        assert_eq!(seen[2], (b"state_building = { level = 2 }".to_vec(), 2, 1));
    }

    #[test]
    fn pop_history_visitor_preserves_complete_root_entries() {
        type PopEvent = (Vec<u8>, i32);
        unsafe extern "C" fn visit(
            context: *mut c_void,
            source: *const u8,
            source_len: usize,
            line: i32,
        ) -> i32 {
            let seen = unsafe { &mut *(context.cast::<Vec<PopEvent>>()) };
            seen.push((
                unsafe { std::slice::from_raw_parts(source, source_len) }.to_vec(),
                line,
            ));
            0
        }
        let source = b"1 = { craftsmen = { size = 10 } }\n2 = { farmers = { size = 20 } }";
        let mut seen: Vec<PopEvent> = Vec::new();
        let mut summary = AlicePopHistoryVisitSummaryV1::default();
        let status = unsafe {
            alice_pop_history_visit_v1(
                source.as_ptr(),
                source.len(),
                Some(visit),
                (&mut seen as *mut Vec<_>).cast(),
                &mut summary,
            )
        };
        assert_eq!(status, 0);
        assert_eq!(summary.abi_version, POP_HISTORY_VISIT_ABI_VERSION);
        assert_eq!(summary.event_count, 2);
        assert_eq!(seen[0], (b"1 = { craftsmen = { size = 10 } }".to_vec(), 1));
        assert_eq!(seen[1], (b"2 = { farmers = { size = 20 } }".to_vec(), 2));
    }

    #[test]
    fn oob_visitor_preserves_complete_root_entries() {
        type OobEvent = (Vec<u8>, i32);
        unsafe extern "C" fn visit(
            context: *mut c_void,
            source: *const u8,
            source_len: usize,
            line: i32,
        ) -> i32 {
            let seen = unsafe { &mut *(context.cast::<Vec<OobEvent>>()) };
            seen.push((
                unsafe { std::slice::from_raw_parts(source, source_len) }.to_vec(),
                line,
            ));
            0
        }

        let source = b"army = { name = \"I Corps\" location = 1 }\nnavy = { name = \"Channel Fleet\" location = 2 }";
        let mut seen: Vec<OobEvent> = Vec::new();
        let mut summary = AliceOobFileVisitSummaryV1::default();
        let status = unsafe {
            alice_oob_file_visit_v1(
                source.as_ptr(),
                source.len(),
                Some(visit),
                (&mut seen as *mut Vec<_>).cast(),
                &mut summary,
            )
        };
        assert_eq!(status, 0);
        assert_eq!(summary.abi_version, OOB_FILE_VISIT_ABI_VERSION);
        assert_eq!(summary.event_count, 2);
        assert_eq!(
            seen[0],
            (b"army = { name = \"I Corps\" location = 1 }".to_vec(), 1)
        );
        assert_eq!(
            seen[1],
            (
                b"navy = { name = \"Channel Fleet\" location = 2 }".to_vec(),
                2
            )
        );
    }

    #[test]
    fn hash_is_stable_across_runs() {
        assert_eq!(
            tag_hash([Tag(*b"ENG"), Tag(*b"FRA"), Tag(*b"PRU")]),
            tag_hash([Tag(*b"ENG"), Tag(*b"FRA"), Tag(*b"PRU")])
        );
    }

    #[test]
    fn registry_visitor_preserves_source_order_and_duplicates() {
        unsafe extern "C" fn visit(
            context: *mut c_void,
            tag: *const u8,
            tag_len: usize,
            path: *const u8,
            path_len: usize,
            line: i32,
        ) -> i32 {
            let seen = unsafe { &mut *(context.cast::<Vec<(Vec<u8>, Vec<u8>, i32)>>()) };
            let tag = unsafe { std::slice::from_raw_parts(tag, tag_len) }.to_vec();
            let path = unsafe { std::slice::from_raw_parts(path, path_len) }.to_vec();
            seen.push((tag, path, line));
            0
        }

        let mut seen: Vec<(Vec<u8>, Vec<u8>, i32)> = Vec::new();
        let source = b"fra = first.txt\nFRA = second.txt\nNOT = rejected.txt";
        let mut summary = AliceCountryRegistrySummaryV2::default();
        let status = unsafe {
            alice_country_registry_visit_v2(
                source.as_ptr(),
                source.len(),
                Some(visit),
                (&mut seen as *mut Vec<_>).cast(),
                &mut summary,
            )
        };
        assert_eq!(status, 0);
        assert_eq!(summary.entry_count, 3);
        assert_eq!(summary.country_count, 2);
        assert_eq!(summary.error_count, 1);
        assert_eq!(seen[0].0, b"fra");
        assert_eq!(seen[1].1, b"second.txt");
        assert_eq!(seen[2].0, b"NOT");
    }

    #[test]
    fn definition_visitor_streams_ordered_native_sink_inputs() {
        type DefinitionEvent = (u32, Vec<u8>, Vec<u8>, u32, i32);

        unsafe extern "C" fn visit(
            context: *mut c_void,
            kind: u32,
            key: *const u8,
            key_len: usize,
            value: *const u8,
            value_len: usize,
            colour: u32,
            line: i32,
        ) -> i32 {
            let seen = unsafe { &mut *(context.cast::<Vec<DefinitionEvent>>()) };
            let key = unsafe { std::slice::from_raw_parts(key, key_len) }.to_vec();
            let value = unsafe { std::slice::from_raw_parts(value, value_len) }.to_vec();
            seen.push((kind, key, value, colour, line));
            0
        }

        let source = b"color={1 2 3} monarchy={4 5 6} template=x.txt party={name=lib trigger={always=yes}} unit_names={infantry={One}}";
        let mut seen: Vec<DefinitionEvent> = Vec::new();
        let mut summary = AliceCountryDefinitionSummaryV1::default();
        let status = unsafe {
            alice_country_definition_visit_v1(
                source.as_ptr(),
                source.len(),
                Some(visit),
                (&mut seen as *mut Vec<_>).cast(),
                &mut summary,
            )
        };
        assert_eq!(status, 0);
        assert_eq!(summary.abi_version, COUNTRY_DEFINITION_ABI_VERSION);
        assert_eq!(summary.command_count, 5);
        assert_eq!(summary.error_count, 0);
        assert_eq!(seen[0].0, COUNTRY_DEFINITION_COLOR);
        assert_eq!(seen[0].3, 0x030201);
        assert_eq!(seen[1].0, COUNTRY_DEFINITION_GOVERNMENT_COLOR);
        assert_eq!(seen[1].1, b"monarchy");
        assert_eq!(seen[2].2, b"x.txt");
        assert_eq!(seen[3].0, COUNTRY_DEFINITION_PARTY);
        assert_eq!(seen[3].2, b"{name=lib trigger={always=yes}}");
        assert_eq!(seen[4].1, b"infantry");
        assert_eq!(seen[4].2, b"{One}");
    }
}
