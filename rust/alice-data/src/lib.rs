//! Phase 3: typed country-tag and province-history loading for Victoria II.
//!
//! This is a deliberately bounded port of the v1.1.4 definitions in
//! `src/parsing/parser_defs.txt` (national_identity_file and
//! province_history_file). It does NOT implement the other game-data parsers
//! or replace the generated C++ scenario loader. Unknown/unsupported fields
//! are preserved as counts, not silently advertised as implemented.
//!
//! File contents are kept as bytes where appropriate to avoid corrupting
//! legacy Windows-1252 text. The CLI uses lossy UTF-8 only for display.

use alice_script::{parse_bytes, Document, Entry, Issue, Span, Value};
use std::collections::{BTreeMap, BTreeSet};
use std::fmt;
use std::fs;
use std::path::{Path, PathBuf};

#[derive(Clone, Copy, Debug, Eq, PartialEq, Hash, Ord, PartialOrd)]
pub struct Tag(pub [u8; 3]);

impl Tag {
    pub fn parse(bytes: &[u8]) -> Option<Self> {
        // The native country registry accepts any three-byte tag and then
        // performs only the reserved-word checks below.  In particular, it
        // does not normalise case.  Keeping the raw bytes is essential for
        // an FFI loader that must build the same `tag_to_int` values as C++.
        if bytes.len() != 3 {
            return None;
        }
        let mut out = [0_u8; 3];
        for (dest, src) in out.iter_mut().zip(bytes) {
            *dest = *src;
        }
        Some(Self(out))
    }
}

impl fmt::Display for Tag {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        for c in self.0 {
            write!(f, "{}", char::from(c))?;
        }
        Ok(())
    }
}

#[derive(Clone, Copy, Debug, Eq, PartialEq, Ord, PartialOrd)]
pub struct Date {
    pub year: u16,
    pub month: u8,
    pub day: u8,
}

impl Date {
    pub const START_1836: Self = Self {
        year: 1836,
        month: 1,
        day: 1,
    };

    pub fn parse(bytes: &[u8]) -> Option<Self> {
        let text = std::str::from_utf8(bytes).ok()?;
        let mut components = text.split('.');
        let year: u16 = components.next()?.parse().ok()?;
        let month: u8 = components.next()?.parse().ok()?;
        let day: u8 = components.next()?.parse().ok()?;
        if components.next().is_some() || year == 0 || !(1..=12).contains(&month) {
            return None;
        }
        let leap =
            year.is_multiple_of(4) && (!year.is_multiple_of(100) || year.is_multiple_of(400));
        let month_days = match month {
            2 if leap => 29,
            2 => 28,
            4 | 6 | 9 | 11 => 30,
            _ => 31,
        };
        if day == 0 || day > month_days {
            return None;
        }
        Some(Self { year, month, day })
    }
}

impl fmt::Display for Date {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        write!(f, "{}.{}.{}", self.year, self.month, self.day)
    }
}

#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum Severity {
    Error,
    Warning,
}

#[derive(Clone, Debug, Eq, PartialEq)]
pub struct Diagnostic {
    pub severity: Severity,
    pub line: i32,
    pub message: String,
}

impl Diagnostic {
    fn error(line: i32, message: impl Into<String>) -> Self {
        Self {
            severity: Severity::Error,
            line,
            message: message.into(),
        }
    }

    fn warning(line: i32, message: impl Into<String>) -> Self {
        Self {
            severity: Severity::Warning,
            line,
            message: message.into(),
        }
    }
}

#[derive(Debug)]
pub struct Loaded<T> {
    pub value: T,
    pub diagnostics: Vec<Diagnostic>,
}

impl<T> Loaded<T> {
    pub fn has_errors(&self) -> bool {
        self.diagnostics
            .iter()
            .any(|d| d.severity == Severity::Error)
    }
}

#[derive(Debug, Clone, Eq, PartialEq)]
pub struct CountryDefinition {
    pub tag: Tag,
    pub country_file: Vec<u8>,
    pub line: i32,
}

/// A scalar `countries.txt` entry in source order.  Unlike
/// [`CountryDefinition`], this retains malformed and reserved tags so the
/// optional C++ callback bridge can hand them to the native error handler and
/// preserve its diagnostics exactly.
#[derive(Debug, Clone, Eq, PartialEq)]
pub struct CountryRegistryEntry {
    pub tag: Vec<u8>,
    pub country_file: Vec<u8>,
    pub line: i32,
}

#[derive(Debug, Default)]
pub struct CountryRegistry {
    /// Every scalar country entry in source order, including duplicates.
    pub entries: Vec<CountryRegistryEntry>,
    /// Last valid definition by exact three-byte tag.  This is used by the
    /// read-only audit and world validator.
    pub definitions: BTreeMap<Tag, CountryDefinition>,
}

// A one-time parent -> children index, avoiding repeated O(n) arena scans.
struct ChildIndex {
    children: Vec<Vec<usize>>,
    root: usize,
}

impl ChildIndex {
    fn new(doc: &Document) -> Self {
        let root = doc.entries.len();
        let mut children = vec![Vec::new(); root + 1];
        for (index, entry) in doc.entries.iter().enumerate() {
            children[entry.parent.unwrap_or(root)].push(index);
        }
        Self { children, root }
    }

    fn root(&self) -> &[usize] {
        &self.children[self.root]
    }
}

fn syntax_diagnostics(issues: &[Issue]) -> Vec<Diagnostic> {
    issues
        .iter()
        .map(|issue| {
            Diagnostic::error(
                issue.line,
                format!(
                    "script syntax {:?} at byte {}",
                    issue.kind, issue.byte_offset
                ),
            )
        })
        .collect()
}

fn label(bytes: &[u8]) -> String {
    String::from_utf8_lossy(bytes).into_owned()
}

fn ascii_eq_ci(lhs: &[u8], rhs: &[u8]) -> bool {
    lhs.len() == rhs.len()
        && lhs
            .iter()
            .zip(rhs)
            .all(|(&left, &right)| left.eq_ignore_ascii_case(&right))
}

fn is_reserved_country_tag(tag: &[u8]) -> bool {
    [b"not".as_slice(), b"and", b"war", b"tag", b"any", b"log"]
        .into_iter()
        .any(|reserved| ascii_eq_ci(tag, reserved))
}

fn is_ambiguous_country_tag(tag: &[u8]) -> bool {
    [b"who".as_slice(), b"oob", b"yes"]
        .into_iter()
        .any(|ambiguous| ascii_eq_ci(tag, ambiguous))
}

fn atom<'a>(entry: &Entry, source: &'a [u8]) -> Option<&'a [u8]> {
    match entry.value {
        Value::Atom(span) => Some(span.bytes(source)),
        _ => None,
    }
}

fn parse_uint(input: &[u8]) -> Option<u32> {
    std::str::from_utf8(input).ok()?.parse::<u32>().ok()
}

fn parse_bool(input: &[u8]) -> Option<bool> {
    match input {
        b"yes" | b"true" | b"1" => Some(true),
        b"no" | b"false" | b"0" => Some(false),
        _ => None,
    }
}

fn tag_field(entry: &Entry, src: &[u8], name: &str, diags: &mut Vec<Diagnostic>) -> Option<Tag> {
    match atom(entry, src).and_then(Tag::parse) {
        Some(value) => Some(value),
        None => {
            diags.push(Diagnostic::error(
                entry.key.map_or(1, |span| span.line),
                format!("{name} must be a 3-character ASCII country tag"),
            ));
            None
        }
    }
}

fn uint_field(entry: &Entry, src: &[u8], name: &str, diags: &mut Vec<Diagnostic>) -> Option<u32> {
    match atom(entry, src).and_then(parse_uint) {
        Some(value) => Some(value),
        None => {
            diags.push(Diagnostic::error(
                entry.key.map_or(1, |span| span.line),
                format!("{name} must be a non-negative integer"),
            ));
            None
        }
    }
}

/// Read `common/countries.txt`. This is the country-registry phase only: it
/// resolves source-order tag -> filename entries, not the individual country
/// definitions or their historical files.  `entries` preserves duplicates for
/// the optional authoritative registry callback; `definitions` is the final
/// exact-tag map used for audits and validation.
pub fn load_country_tags(source: &[u8]) -> Loaded<CountryRegistry> {
    let doc = parse_bytes(source);
    let index = ChildIndex::new(&doc);
    let mut diags = syntax_diagnostics(&doc.issues);
    let mut registry = CountryRegistry::default();
    for &id in index.root() {
        let entry = &doc.entries[id];
        let line = entry.key.map_or(1, |s| s.line);
        let Some(raw_key) = entry.key.map(|s| s.bytes(source)) else {
            diags.push(Diagnostic::error(line, "expected TAG = \"country file\""));
            continue;
        };
        if ascii_eq_ci(raw_key, b"dynamic_tags") {
            // v1.1.4 explicitly discards this optional control.
            continue;
        }
        let Some(path) = atom(entry, source) else {
            diags.push(Diagnostic::error(
                line,
                format!("country {} needs a file path", label(raw_key)),
            ));
            continue;
        };
        registry.entries.push(CountryRegistryEntry {
            tag: raw_key.to_vec(),
            country_file: path.to_vec(),
            line,
        });
        let Some(tag) = Tag::parse(raw_key) else {
            diags.push(Diagnostic::error(
                line,
                format!("invalid country tag {}", label(raw_key)),
            ));
            continue;
        };
        if is_reserved_country_tag(raw_key) {
            diags.push(Diagnostic::error(
                line,
                format!("reserved country tag {tag}"),
            ));
            continue;
        }
        if is_ambiguous_country_tag(raw_key) {
            diags.push(Diagnostic::warning(
                line,
                format!("potentially ambiguous country tag {tag}"),
            ));
        }
        let definition = CountryDefinition {
            tag,
            country_file: path.to_vec(),
            line,
        };
        if registry.definitions.insert(tag, definition).is_some() {
            diags.push(Diagnostic::warning(
                line,
                format!("duplicate country tag {tag} (last definition retained)"),
            ));
        }
    }
    Loaded {
        value: registry,
        diagnostics: diags,
    }
}

/// The packed 24-bit colour representation used by the native
/// `color_from_3i` parser.  The three input components are intentionally
/// folded exactly as the C++ implementation does, so values outside the
/// byte range wrap rather than being clamped.
#[derive(Debug, Clone, Copy, Eq, PartialEq)]
pub struct CountryColor {
    pub value: u32,
    pub line: i32,
}

#[derive(Debug, Clone, Eq, PartialEq)]
pub struct CountryPartyField {
    /// `ideology`, `name`, `start_date`, `end_date`, or a party issue key.
    /// The state-application layer resolves the name against the same C++
    /// definition maps as the native parser.
    pub key: Vec<u8>,
    pub value: Vec<u8>,
    pub line: i32,
}

/// One uncompiled party trigger block, including its source braces.
///
/// Party trigger syntax belongs to the separate trigger compiler.  Retaining
/// these original bytes keeps this static-country parser lossless while making
/// the remaining compiler integration explicit.
#[derive(Debug, Clone, Eq, PartialEq)]
pub struct CountryPartyTrigger {
    pub source: Vec<u8>,
    pub line: i32,
}

#[derive(Debug, Clone, Eq, PartialEq)]
pub struct CountryParty {
    pub line: i32,
    /// Entire source group, including braces, for the native trigger compiler
    /// used by the transitional C++ state sink.
    pub source: Vec<u8>,
    pub fields: Vec<CountryPartyField>,
    /// Trigger blocks remain uncompiled here because they use the separate
    /// trigger grammar rather than the country-file grammar implemented here.
    pub triggers: Vec<CountryPartyTrigger>,
    pub unsupported_items: usize,
}

#[derive(Debug, Clone, Eq, PartialEq)]
pub enum CountryDefinitionCommand {
    Color(CountryColor),
    GovernmentColor {
        government: Vec<u8>,
        color: CountryColor,
    },
    Template {
        path: Vec<u8>,
        line: i32,
    },
    Party(CountryParty),
    UnitNames {
        unit_type: Vec<u8>,
        names: Vec<Vec<u8>>,
        /// Entire source group, including braces. The transitional state sink
        /// uses this to retain native diagnostics for unknown unit types.
        source: Vec<u8>,
        line: i32,
    },
    GraphicalCulture {
        value: Vec<u8>,
        line: i32,
    },
}

fn source_group_bytes(value: &Value, source: &[u8]) -> Vec<u8> {
    let Value::Group { open, close } = value else {
        return Vec::new();
    };
    let end = close.map_or(source.len(), |span| span.end());
    source[open.start..end].to_vec()
}

/// Parsed contents of one `common/countries/*.txt` definition file.
///
/// Commands preserve source order, which matters because a template is parsed
/// immediately by the native loader and can be overridden by later commands
/// in the containing country file.  The structure is deliberately separate
/// from [`CountryDefinition`], which represents the `countries.txt` registry
/// entry pointing to this file.
#[derive(Debug, Default, Clone, Eq, PartialEq)]
pub struct CountryDefinitionFile {
    pub commands: Vec<CountryDefinitionCommand>,
    pub unsupported_items: usize,
}

fn parse_country_color(
    doc: &Document,
    index: &ChildIndex,
    group: usize,
    source: &[u8],
    diags: &mut Vec<Diagnostic>,
) -> CountryColor {
    let line = doc.entries[group].key.map_or(1, |span| span.line);
    let mut value = 0_u32;
    for &child in &index.children[group] {
        let entry = &doc.entries[child];
        match (entry.key, &entry.value) {
            (None, Value::Atom(component)) => {
                // `parse_int` in v1.1.4 leaves its initial zero on malformed
                // input.  Keep the loaded value compatible while reporting a
                // Rust diagnostic that prevents an authoritative caller from
                // accepting malformed data unnoticed.
                let component_value = std::str::from_utf8(component.bytes(source))
                    .ok()
                    .and_then(|text| text.parse::<i32>().ok());
                let component_value = match component_value {
                    Some(component_value) => component_value,
                    None => {
                        diags.push(Diagnostic::error(
                            component.line,
                            "country colour component must be a signed integer",
                        ));
                        0
                    }
                };
                value = (value >> 8) | (((component_value as u32) & 0xff) << 16);
            }
            _ => diags.push(Diagnostic::error(
                entry.key.map_or(line, |span| span.line),
                "country colour accepts only free integer components",
            )),
        }
    }
    CountryColor { value, line }
}

fn parse_country_party(
    doc: &Document,
    index: &ChildIndex,
    group: usize,
    source: &[u8],
    diags: &mut Vec<Diagnostic>,
) -> CountryParty {
    let line = doc.entries[group].key.map_or(1, |span| span.line);
    let mut party = CountryParty {
        line,
        source: source_group_bytes(&doc.entries[group].value, source),
        fields: Vec::new(),
        triggers: Vec::new(),
        unsupported_items: 0,
    };
    for &child in &index.children[group] {
        let entry = &doc.entries[child];
        match (entry.key, &entry.value) {
            (Some(key), Value::Group { open, close })
                if ascii_eq_ci(key.bytes(source), b"trigger") =>
            {
                let end = close.map_or(source.len(), |span| span.end());
                party.triggers.push(CountryPartyTrigger {
                    source: source[open.start..end].to_vec(),
                    line: key.line,
                });
            }
            (Some(key), Value::Atom(_)) if ascii_eq_ci(key.bytes(source), b"trigger") => {
                party.unsupported_items += 1;
                diags.push(Diagnostic::error(
                    key.line,
                    "country party trigger must be a group",
                ));
            }
            (Some(key), Value::Atom(value)) => party.fields.push(CountryPartyField {
                key: key.bytes(source).to_vec(),
                value: value.bytes(source).to_vec(),
                line: key.line,
            }),
            _ => {
                party.unsupported_items += 1;
                diags.push(Diagnostic::error(
                    entry.key.map_or(line, |span| span.line),
                    "unsupported item in country party definition",
                ));
            }
        }
    }
    party
}

type ParsedCountryUnitNames = (Vec<u8>, Vec<Vec<u8>>, Vec<u8>, i32);

fn parse_country_unit_names(
    doc: &Document,
    index: &ChildIndex,
    group: usize,
    source: &[u8],
    diags: &mut Vec<Diagnostic>,
) -> Vec<ParsedCountryUnitNames> {
    let mut result = Vec::new();
    for &child in &index.children[group] {
        let entry = &doc.entries[child];
        let Some(unit_type) = entry.key else {
            diags.push(Diagnostic::error(
                1,
                "unit_names requires named unit-type groups",
            ));
            continue;
        };
        let Value::Group { .. } = entry.value else {
            diags.push(Diagnostic::error(
                unit_type.line,
                "unit_names entry must be a group",
            ));
            continue;
        };
        let mut names = Vec::new();
        for &name_id in &index.children[child] {
            let name = &doc.entries[name_id];
            match (name.key, &name.value) {
                (None, Value::Atom(value)) => {
                    let raw = value.bytes(source);
                    // This mirrors unit_names_list::free_value exactly.
                    if raw.len() > 2 {
                        names.push(raw.to_vec());
                    }
                }
                _ => diags.push(Diagnostic::error(
                    name.key.map_or(unit_type.line, |span| span.line),
                    "unit-name list accepts only free text values",
                )),
            }
        }
        result.push((
            unit_type.bytes(source).to_vec(),
            names,
            source_group_bytes(&entry.value, source),
            unit_type.line,
        ));
    }
    result
}

/// Parse the static country-definition grammar used by
/// `common/countries/*.txt`.
///
/// This owns the country-file syntax and command ordering.  Template contents
/// and party trigger programs are separate parsers in the native engine, so
/// they are represented explicitly rather than hidden behind a fake complete
/// loader claim. `graphical_culture` is retained because the renderer resolves
/// Victoria II avatar actors from it at runtime.
pub fn load_country_definition(source: &[u8]) -> Loaded<CountryDefinitionFile> {
    let doc = parse_bytes(source);
    let index = ChildIndex::new(&doc);
    let mut diags = syntax_diagnostics(&doc.issues);
    let mut definition = CountryDefinitionFile::default();
    for &id in index.root() {
        let entry = &doc.entries[id];
        let line = entry.key.map_or(1, |span| span.line);
        let Some(key) = entry.key else {
            definition.unsupported_items += 1;
            diags.push(Diagnostic::error(
                line,
                "unexpected free item in country definition",
            ));
            continue;
        };
        let name = key.bytes(source);
        match &entry.value {
            Value::Group { .. } if ascii_eq_ci(name, b"color") => {
                definition
                    .commands
                    .push(CountryDefinitionCommand::Color(parse_country_color(
                        &doc, &index, id, source, &mut diags,
                    )));
            }
            Value::Group { .. } if ascii_eq_ci(name, b"party") => {
                definition
                    .commands
                    .push(CountryDefinitionCommand::Party(parse_country_party(
                        &doc, &index, id, source, &mut diags,
                    )));
            }
            Value::Group { .. } if ascii_eq_ci(name, b"unit_names") => {
                for (unit_type, names, unit_source, unit_line) in
                    parse_country_unit_names(&doc, &index, id, source, &mut diags)
                {
                    definition
                        .commands
                        .push(CountryDefinitionCommand::UnitNames {
                            unit_type,
                            names,
                            source: unit_source,
                            line: unit_line,
                        });
                }
            }
            Value::Group { .. } => {
                definition
                    .commands
                    .push(CountryDefinitionCommand::GovernmentColor {
                        government: name.to_vec(),
                        color: parse_country_color(&doc, &index, id, source, &mut diags),
                    });
            }
            Value::Atom(value) if ascii_eq_ci(name, b"template") => {
                definition
                    .commands
                    .push(CountryDefinitionCommand::Template {
                        path: value.bytes(source).to_vec(),
                        line,
                    });
            }
            Value::Atom(value) if ascii_eq_ci(name, b"graphical_culture") => {
                definition.commands.push(CountryDefinitionCommand::GraphicalCulture {
                    value: value.bytes(source).to_vec(),
                    line,
                });
            }
            _ => {
                definition.unsupported_items += 1;
                diags.push(Diagnostic::error(
                    line,
                    format!("unsupported country-definition field {}", label(name)),
                ));
            }
        }
    }
    Loaded {
        value: definition,
        diagnostics: diags,
    }
}

#[derive(Debug, Clone, Eq, PartialEq)]
pub struct CountryReference {
    pub field: &'static str,
    pub tag: Tag,
    pub line: i32,
}

#[derive(Debug, Default, Clone, Eq, PartialEq)]
pub struct ProvinceHistory {
    pub owner: Option<Tag>,
    pub controller: Option<Tag>,
    pub cores: BTreeSet<Tag>,
    pub trade_goods: Option<Vec<u8>>,
    pub terrain: Option<Vec<u8>>,
    pub life_rating: Option<u32>,
    pub colonial: Option<bool>,
    pub is_slave: Option<bool>,
    /// Known simple scalar province buildings only; unsupported grouped
    /// buildings, party loyalty, etc. are counted in `unsupported_fields`.
    pub buildings: BTreeMap<Vec<u8>, u32>,
    pub unsupported_fields: usize,
    /// Every applied country-tag reference (including changes later reversed).
    pub references: Vec<CountryReference>,
    pub applied_date_blocks: usize,
    pub skipped_future_blocks: usize,
    /// Every native province-history statement selected by Rust's outer
    /// traversal, retained in original source order. C++ applies these raw
    /// statements through its existing province-history callbacks.
    pub events: Vec<ProvinceHistoryEvent>,
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct ProvinceHistoryEvent {
    pub source: Vec<u8>,
    pub line: i32,
    pub in_dated_block: bool,
}

/// Raw top-level population-history entry. Population files do not contain
/// dated blocks themselves: the enclosing `history/pops/<date>` directory
/// selects the snapshot. Rust preserves the native parser's source order and
/// C++ retains ownership of all population/world-state mutation.
#[derive(Debug, Default, Clone, PartialEq, Eq)]
pub struct PopHistory {
    pub events: Vec<PopHistoryEvent>,
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct PopHistoryEvent {
    pub source: Vec<u8>,
    pub line: i32,
}

/// Traverse one text population-history file in source order.  The entries
/// are deliberately raw complete statements (`province_id = { ... }`): this
/// preserves the native generated parser's broad mod compatibility while
/// moving outer-document tokenisation to Rust.
pub fn load_pop_history(source: &[u8]) -> Loaded<PopHistory> {
    let doc = parse_bytes(source);
    let index = ChildIndex::new(&doc);
    let mut history = PopHistory::default();
    for &id in &index.children[index.root] {
        let entry = &doc.entries[id];
        let (event_source, line) = history_event_source(entry, source);
        history.events.push(PopHistoryEvent {
            source: event_source,
            line,
        });
    }
    Loaded {
        value: history,
        diagnostics: syntax_diagnostics(&doc.issues),
    }
}

/// OOB files use the same complete-root-statement transport as population
/// history. The native loader still owns tag resolution, year-directory
/// selection, and all army/navy/leader state mutation.
pub type OobFile = PopHistory;
pub type OobEvent = PopHistoryEvent;

pub fn load_oob_file(source: &[u8]) -> Loaded<OobFile> {
    load_pop_history(source)
}

/// Source-ordered war-history document.  Unlike POP/OOB history, dated war
/// blocks are semantically ordered mutations of a single war, so their raw
/// statements are retained as one document rather than replayed separately.
#[derive(Debug, Default, Clone, PartialEq, Eq)]
pub struct WarHistory {
    pub name: Option<Vec<u8>>,
    pub dated_blocks: usize,
    pub events: Vec<PopHistoryEvent>,
}

/// Parse a war-history file without applying it.  The native war sink remains
/// authoritative for war creation and effects; this typed outer pass records
/// every top-level statement and identifies date-labelled blocks for parity
/// auditing and the FFI visitor.
pub fn load_war_history(source: &[u8]) -> Loaded<WarHistory> {
    let doc = parse_bytes(source);
    let index = ChildIndex::new(&doc);
    let mut history = WarHistory::default();
    for &id in &index.children[index.root] {
        let entry = &doc.entries[id];
        let (event_source, line) = history_event_source(entry, source);
        if entry.key.as_ref().is_some_and(|key| key.bytes(source) == b"name") {
            history.name = Some(event_source.clone());
        }
        if entry.key.as_ref().is_some_and(|key| {
            let text = std::str::from_utf8(key.bytes(source)).ok();
            text.is_some_and(|s| s.as_bytes().iter().filter(|&&c| c == b'.').count() == 2 && s.as_bytes()[0].is_ascii_digit())
        }) {
            history.dated_blocks += 1;
        }
        history.events.push(PopHistoryEvent { source: event_source, line });
    }
    Loaded { value: history, diagnostics: syntax_diagnostics(&doc.issues) }
}

fn is_province_building(name: &[u8]) -> bool {
    name == b"railroad"
        || name == b"fort"
        || name == b"naval_base"
        || name == b"bank"
        || name == b"university"
}

fn apply_province_atom(
    entry: &Entry,
    name: &[u8],
    src: &[u8],
    history: &mut ProvinceHistory,
    diags: &mut Vec<Diagnostic>,
) {
    match name {
        b"owner" => {
            if let Some(tag) = tag_field(entry, src, "owner", diags) {
                history.owner = Some(tag);
                history.references.push(CountryReference {
                    field: "owner",
                    tag,
                    line: entry.key.unwrap().line,
                });
            }
        }
        b"controller" => {
            if let Some(tag) = tag_field(entry, src, "controller", diags) {
                history.controller = Some(tag);
                history.references.push(CountryReference {
                    field: "controller",
                    tag,
                    line: entry.key.unwrap().line,
                });
            }
        }
        b"add_core" => {
            if let Some(tag) = tag_field(entry, src, "add_core", diags) {
                history.cores.insert(tag);
                history.references.push(CountryReference {
                    field: "add_core",
                    tag,
                    line: entry.key.unwrap().line,
                });
            }
        }
        b"remove_core" => {
            if let Some(tag) = tag_field(entry, src, "remove_core", diags) {
                history.cores.remove(&tag);
                history.references.push(CountryReference {
                    field: "remove_core",
                    tag,
                    line: entry.key.unwrap().line,
                });
            }
        }
        b"life_rating" => {
            if let Some(value) = uint_field(entry, src, "life_rating", diags) {
                history.life_rating = Some(value);
            }
        }
        b"colony" | b"colonial" => {
            if let Some(value) = uint_field(entry, src, "colony", diags) {
                history.colonial = Some(value != 0);
            }
        }
        b"trade_goods" => {
            if let Some(value) = atom(entry, src) {
                history.trade_goods = Some(value.to_vec());
            }
        }
        b"terrain" => {
            if let Some(value) = atom(entry, src) {
                history.terrain = Some(value.to_vec());
            }
        }
        b"is_slave" => {
            let parsed = atom(entry, src).and_then(parse_bool);
            if let Some(value) = parsed {
                history.is_slave = Some(value);
            } else {
                diags.push(Diagnostic::error(
                    entry.key.map_or(1, |s| s.line),
                    "is_slave must be yes/no",
                ));
            }
        }
        _ if is_province_building(name) => {
            if let Some(level) = uint_field(entry, src, &label(name), diags) {
                history.buildings.insert(name.to_vec(), level);
            }
        }
        // v1.1.4 also accepts more values through #any. We deliberately do
        // not assume arbitrary unknown keys are buildings.
        _ => history.unsupported_fields += 1,
    }
}

/// Read a province history file into a typed **snapshot at `as_of`**.
/// Dated groups are applied in source order if their date is <= as_of,
/// matching the `enter_dated_block` handler in v1.1.4. We intentionally do
/// not reorder dated blocks or invent a new historical event schedule.
pub fn load_province_history(source: &[u8], as_of: Date) -> Loaded<ProvinceHistory> {
    let doc = parse_bytes(source);
    let index = ChildIndex::new(&doc);
    let mut diags = syntax_diagnostics(&doc.issues);
    let mut history = ProvinceHistory::default();

    // Stack of (container, next child). This avoids recursion on malformed
    // deeply nested files. Root index is the synthetic last arena slot.
    let mut frames: Vec<(usize, usize, bool)> = vec![(index.root, 0, false)];
    while let Some((parent, position, in_dated_block)) = frames.last_mut() {
        let Some(&id) = index.children[*parent].get(*position) else {
            frames.pop();
            continue;
        };
        *position += 1;
        let entry = &doc.entries[id];
        let Some(name) = entry.key.map(|span| span.bytes(source)) else {
            history.unsupported_fields += 1;
            let (event_source, line) = history_event_source(entry, source);
            history.events.push(ProvinceHistoryEvent {
                source: event_source,
                line,
                in_dated_block: *in_dated_block,
            });
            continue;
        };
        match entry.value {
            Value::Group { .. } => {
                if let Some(date) = Date::parse(name) {
                    if date <= as_of {
                        history.applied_date_blocks += 1;
                        frames.push((id, 0, true));
                    } else {
                        history.skipped_future_blocks += 1;
                    }
                } else {
                    // e.g. state_building, party_loyalty, rgo_distribution.
                    history.unsupported_fields += 1;
                    let (event_source, line) = history_event_source(entry, source);
                    history.events.push(ProvinceHistoryEvent {
                        source: event_source,
                        line,
                        in_dated_block: *in_dated_block,
                    });
                }
            }
            Value::Atom(_) => {
                apply_province_atom(entry, name, source, &mut history, &mut diags);
                let (event_source, line) = history_event_source(entry, source);
                history.events.push(ProvinceHistoryEvent {
                    source: event_source,
                    line,
                    in_dated_block: *in_dated_block,
                });
            }
            Value::Missing => {
                diags.push(Diagnostic::error(
                    entry.key.map_or(1, |s| s.line),
                    format!("missing value for {}", label(name)),
                ));
                let (event_source, line) = history_event_source(entry, source);
                history.events.push(ProvinceHistoryEvent {
                    source: event_source,
                    line,
                    in_dated_block: *in_dated_block,
                });
            }
        }
    }
    Loaded {
        value: history,
        diagnostics: diags,
    }
}

/// Typed, read-only snapshot of the scalar country-history surface.  This is
/// intentionally an audit parser for now: the established C++ country-history
/// callbacks remain authoritative for world-state construction.
#[derive(Debug, Default, Clone, PartialEq)]
pub struct CountryHistory {
    pub capital: Option<u32>,
    pub colonial_points: Option<i32>,
    pub primary_culture: Option<Vec<u8>>,
    pub accepted_cultures: BTreeSet<Vec<u8>>,
    pub religion: Option<Vec<u8>>,
    pub government: Option<Vec<u8>>,
    pub national_value: Option<Vec<u8>>,
    pub schools: Option<Vec<u8>>,
    pub ruling_party: Option<Vec<u8>>,
    pub civilized: Option<bool>,
    pub releasable_vassal: Option<bool>,
    pub plurality: Option<f32>,
    pub prestige: Option<f32>,
    pub literacy: Option<f32>,
    pub consciousness: Option<f32>,
    pub nonstate_consciousness: Option<f32>,
    pub unsupported_fields: usize,
    pub applied_date_blocks: usize,
    pub skipped_future_blocks: usize,
    /// Every native country-history statement selected by Rust's outer
    /// traversal, in original source order.  This is intentionally raw bytes:
    /// the C++ side retains ownership of typed world-state callbacks and uses
    /// the original parser for individual fields/groups.
    pub events: Vec<CountryHistoryEvent>,
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct CountryHistoryEvent {
    pub source: Vec<u8>,
    pub line: i32,
    pub in_dated_block: bool,
}

fn history_event_source(entry: &Entry, source: &[u8]) -> (Vec<u8>, i32) {
    let (start, line) = match entry.key {
        Some(key) => (key.start, key.line),
        None => match entry.value {
            Value::Atom(span) => (span.start, span.line),
            Value::Group { open, .. } => (open.start, open.line),
            Value::Missing => entry
                .association_span
                .map_or((0, 1), |span| (span.start, span.line)),
        },
    };
    let end = match entry.value {
        Value::Atom(span) => span.end() + usize::from(span.quoted),
        Value::Group { close, .. } => close.map_or(source.len(), Span::end),
        Value::Missing => entry.association_span.map_or(start, Span::end),
    };
    (source[start..end.min(source.len())].to_vec(), line)
}

fn country_history_float(
    entry: &Entry,
    src: &[u8],
    name: &str,
    diags: &mut Vec<Diagnostic>,
) -> Option<f32> {
    match atom(entry, src).and_then(|value| std::str::from_utf8(value).ok()?.parse::<f32>().ok()) {
        Some(value) => Some(value),
        None => {
            diags.push(Diagnostic::error(
                entry.key.map_or(1, |span| span.line),
                format!("{name} must be a number"),
            ));
            None
        }
    }
}

fn country_history_i32(
    entry: &Entry,
    src: &[u8],
    name: &str,
    diags: &mut Vec<Diagnostic>,
) -> Option<i32> {
    match atom(entry, src).and_then(|value| std::str::from_utf8(value).ok()?.parse::<i32>().ok()) {
        Some(value) => Some(value),
        None => {
            diags.push(Diagnostic::error(
                entry.key.map_or(1, |span| span.line),
                format!("{name} must be a signed integer"),
            ));
            None
        }
    }
}

fn country_history_bool(
    entry: &Entry,
    src: &[u8],
    name: &str,
    diags: &mut Vec<Diagnostic>,
) -> Option<bool> {
    match atom(entry, src).and_then(parse_bool) {
        Some(value) => Some(value),
        None => {
            diags.push(Diagnostic::error(
                entry.key.map_or(1, |span| span.line),
                format!("{name} must be yes/no"),
            ));
            None
        }
    }
}

fn apply_country_history_atom(
    entry: &Entry,
    name: &[u8],
    src: &[u8],
    history: &mut CountryHistory,
    diags: &mut Vec<Diagnostic>,
) {
    match name {
        b"capital" => history.capital = uint_field(entry, src, "capital", diags),
        b"colonial_points" => {
            history.colonial_points = country_history_i32(entry, src, "colonial_points", diags)
        }
        b"primary_culture" => history.primary_culture = atom(entry, src).map(ToOwned::to_owned),
        b"culture" => {
            if let Some(value) = atom(entry, src) {
                history.accepted_cultures.insert(value.to_vec());
            }
        }
        b"remove_culture" => {
            if let Some(value) = atom(entry, src) {
                history.accepted_cultures.remove(value);
            }
        }
        b"religion" => history.religion = atom(entry, src).map(ToOwned::to_owned),
        b"government" => history.government = atom(entry, src).map(ToOwned::to_owned),
        b"nationalvalue" => history.national_value = atom(entry, src).map(ToOwned::to_owned),
        b"schools" => history.schools = atom(entry, src).map(ToOwned::to_owned),
        b"ruling_party" => history.ruling_party = atom(entry, src).map(ToOwned::to_owned),
        b"civilized" => history.civilized = country_history_bool(entry, src, "civilized", diags),
        b"is_releasable_vassal" => {
            history.releasable_vassal =
                country_history_bool(entry, src, "is_releasable_vassal", diags)
        }
        b"plurality" => history.plurality = country_history_float(entry, src, "plurality", diags),
        b"prestige" => history.prestige = country_history_float(entry, src, "prestige", diags),
        b"literacy" => history.literacy = country_history_float(entry, src, "literacy", diags),
        b"consciousness" => {
            history.consciousness = country_history_float(entry, src, "consciousness", diags)
        }
        b"nonstate_consciousness" => {
            history.nonstate_consciousness =
                country_history_float(entry, src, "nonstate_consciousness", diags)
        }
        _ => history.unsupported_fields += 1,
    }
}

/// Read scalar country-history assignments into the snapshot active at
/// `as_of`. Dated groups retain source order and only apply when their date is
/// at or before that date, matching the native `enter_country_file_dated_block`
/// selection rule. Nested non-date groups are deliberately counted as
/// unsupported rather than guessed at.
pub fn load_country_history(source: &[u8], as_of: Date) -> Loaded<CountryHistory> {
    let doc = parse_bytes(source);
    let index = ChildIndex::new(&doc);
    let mut diags = syntax_diagnostics(&doc.issues);
    let mut history = CountryHistory::default();
    let mut frames: Vec<(usize, usize, bool)> = vec![(index.root, 0, false)];
    while let Some((parent, position, in_dated_block)) = frames.last_mut() {
        let Some(&id) = index.children[*parent].get(*position) else {
            frames.pop();
            continue;
        };
        *position += 1;
        let entry = &doc.entries[id];
        let Some(name) = entry.key.map(|span| span.bytes(source)) else {
            history.unsupported_fields += 1;
            let (event_source, line) = history_event_source(entry, source);
            history.events.push(CountryHistoryEvent {
                source: event_source,
                line,
                in_dated_block: *in_dated_block,
            });
            continue;
        };
        match entry.value {
            Value::Atom(_) => {
                apply_country_history_atom(entry, name, source, &mut history, &mut diags);
                let (event_source, line) = history_event_source(entry, source);
                history.events.push(CountryHistoryEvent {
                    source: event_source,
                    line,
                    in_dated_block: *in_dated_block,
                });
            }
            Value::Group { .. } => match Date::parse(name) {
                Some(date) if date <= as_of => {
                    history.applied_date_blocks += 1;
                    frames.push((id, 0, true));
                }
                Some(_) => history.skipped_future_blocks += 1,
                None => {
                    history.unsupported_fields += 1;
                    let (event_source, line) = history_event_source(entry, source);
                    history.events.push(CountryHistoryEvent {
                        source: event_source,
                        line,
                        in_dated_block: *in_dated_block,
                    });
                }
            },
            Value::Missing => {
                diags.push(Diagnostic::error(
                    entry.key.map_or(1, |s| s.line),
                    format!("missing value for {}", label(name)),
                ));
                let (event_source, line) = history_event_source(entry, source);
                history.events.push(CountryHistoryEvent {
                    source: event_source,
                    line,
                    in_dated_block: *in_dated_block,
                });
            }
        }
    }
    Loaded {
        value: history,
        diagnostics: diags,
    }
}

#[derive(Debug, Default)]
pub struct WorldValidation {
    pub country_count: usize,
    pub province_file_count: usize,
    pub province_ids: BTreeSet<u32>,
    pub applied_dated_blocks: usize,
    pub skipped_dated_blocks: usize,
    pub unsupported_fields: usize,
    pub diagnostics: Vec<(PathBuf, Diagnostic)>,
}

impl WorldValidation {
    pub fn error_count(&self) -> usize {
        self.diagnostics
            .iter()
            .filter(|(_, d)| d.severity == Severity::Error)
            .count()
    }
    pub fn warning_count(&self) -> usize {
        self.diagnostics
            .iter()
            .filter(|(_, d)| d.severity == Severity::Warning)
            .count()
    }
}

fn collect_txt_files(directory: &Path, files: &mut Vec<PathBuf>) -> std::io::Result<()> {
    for entry in fs::read_dir(directory)? {
        let entry = entry?;
        let path = entry.path();
        if path.is_dir() {
            collect_txt_files(&path, files)?;
        } else if path
            .extension()
            .is_some_and(|ext| ext.to_string_lossy().eq_ignore_ascii_case("txt"))
        {
            files.push(path);
        }
    }
    Ok(())
}

fn numeric_filename_prefix(path: &Path) -> Option<u32> {
    let stem = path.file_stem()?.to_string_lossy();
    let prefix = stem
        .as_bytes()
        .iter()
        .take_while(|b| b.is_ascii_digit())
        .count();
    if prefix == 0 {
        return None;
    }
    stem[..prefix].parse::<u32>().ok().filter(|id| *id > 0)
}

/// Read a vanilla-style Victoria II root (`common/countries.txt` and
/// `history/provinces/**.txt`) and cross-check owners/controllers/cores.
/// This does not resolve mod load order, packed game resources, or the rest
/// of the scenario graph.
pub fn validate_world_root(root: &Path, as_of: Date) -> std::io::Result<WorldValidation> {
    let tags_path = root.join("common").join("countries.txt");
    let history_path = root.join("history").join("provinces");
    let tags_bytes = fs::read(&tags_path)?;
    let tags = load_country_tags(&tags_bytes);
    let mut summary = WorldValidation {
        country_count: tags.value.definitions.len(),
        ..WorldValidation::default()
    };
    summary
        .diagnostics
        .extend(tags.diagnostics.into_iter().map(|d| (tags_path.clone(), d)));

    let mut files = Vec::new();
    collect_txt_files(&history_path, &mut files)?;
    files.sort();
    for path in files {
        let bytes = fs::read(&path)?;
        let loaded = load_province_history(&bytes, as_of);
        summary.province_file_count += 1;
        summary.applied_dated_blocks += loaded.value.applied_date_blocks;
        summary.skipped_dated_blocks += loaded.value.skipped_future_blocks;
        summary.unsupported_fields += loaded.value.unsupported_fields;
        summary
            .diagnostics
            .extend(loaded.diagnostics.into_iter().map(|d| (path.clone(), d)));
        if let Some(id) = numeric_filename_prefix(&path) {
            if !summary.province_ids.insert(id) {
                summary.diagnostics.push((
                    path.clone(),
                    Diagnostic::warning(1, format!("duplicate province ID {id}")),
                ));
            }
        } else {
            summary.diagnostics.push((
                path.clone(),
                Diagnostic::warning(1, "unrecognized province filename ID"),
            ));
        }
        for reference in &loaded.value.references {
            if !tags.value.definitions.contains_key(&reference.tag) {
                summary.diagnostics.push((
                    path.clone(),
                    Diagnostic::error(
                        reference.line,
                        format!(
                            "{} references undefined country tag {}",
                            reference.field, reference.tag
                        ),
                    ),
                ));
            }
        }
    }
    Ok(summary)
}

/// Display helper; raw bytes remain available in every stored field.
pub fn display_bytes(bytes: &[u8]) -> String {
    label(bytes)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn date_validation_including_leap_years() {
        assert_eq!(
            Date::parse(b"1836.2.29"),
            Some(Date {
                year: 1836,
                month: 2,
                day: 29
            })
        );
        assert_eq!(Date::parse(b"1900.2.29"), None);
        assert_eq!(Date::parse(b"1836.13.1"), None);
        assert_eq!(Date::parse(b"1836.1.0"), None);
        assert_eq!(Date::parse(b"1836.1.1.4"), None);
    }

    #[test]
    fn country_tag_loading_reports_duplicates_and_reserved() {
        let result = load_country_tags(
            b"FRA = \"countries/France.txt\"\nFRA = another.txt\nNOT = x.txt\nENG = good.txt",
        );
        assert_eq!(result.value.definitions.len(), 2);
        assert_eq!(result.value.entries.len(), 4);
        assert!(result
            .diagnostics
            .iter()
            .any(|d| d.message.contains("duplicate")));
        assert!(result
            .diagnostics
            .iter()
            .any(|d| d.message.contains("reserved")));
        assert!(result.has_errors());
        assert_eq!(
            result
                .value
                .definitions
                .get(&Tag(*b"FRA"))
                .unwrap()
                .country_file,
            b"another.txt"
        );
    }

    #[test]
    fn province_snapshots_follow_alice_source_order() {
        let src = b"owner = ENG add_core = ENG trade_goods = coal\n\
             1840.1.1 = { owner = FRA add_core = FRA remove_core = ENG railroad = 2 }\n\
             1839.1.1 = { controller = FRA }\n\
             1842.1.1 = { owner = PRU }";
        let early = load_province_history(src, Date::START_1836);
        assert!(!early.has_errors(), "{:?}", early.diagnostics);
        assert_eq!(early.value.owner, Some(Tag(*b"ENG")));
        assert_eq!(early.value.cores, BTreeSet::from([Tag(*b"ENG")]));
        assert_eq!(early.value.skipped_future_blocks, 3);
        let later = load_province_history(
            src,
            Date {
                year: 1841,
                month: 1,
                day: 1,
            },
        );
        assert!(!later.has_errors(), "{:?}", later.diagnostics);
        assert_eq!(later.value.owner, Some(Tag(*b"FRA")));
        assert_eq!(later.value.controller, Some(Tag(*b"FRA")));
        assert_eq!(later.value.cores, BTreeSet::from([Tag(*b"FRA")]));
        assert_eq!(later.value.buildings.get(b"railroad".as_slice()), Some(&2));
        assert_eq!(later.value.applied_date_blocks, 2);
        assert_eq!(later.value.events.len(), 8);
        assert_eq!(later.value.events[0].source, b"owner = ENG");
        assert!(!later.value.events[0].in_dated_block);
        assert_eq!(later.value.events[3].source, b"owner = FRA");
        assert!(later.value.events[3].in_dated_block);
    }

    #[test]
    fn unknown_group_is_counted_not_applied() {
        let src =
            b"owner=ENG state_building = { level=2 building=cement_factory } 1840.1.1={owner=FRA}";
        let result = load_province_history(src, Date::START_1836);
        assert_eq!(result.value.owner, Some(Tag(*b"ENG")));
        assert_eq!(result.value.unsupported_fields, 1);
        assert_eq!(result.value.skipped_future_blocks, 1);
    }

    #[test]
    fn invalid_core_and_numeric_fields_are_diagnosed() {
        let result = load_province_history(
            b"add_core = XX life_rating = potato is_slave = maybe",
            Date::START_1836,
        );
        assert_eq!(result.diagnostics.len(), 3);
        assert!(result.has_errors());
    }

    #[test]
    fn legacy_bytes_preserved_in_country_paths() {
        let result = load_country_tags(b"FRA = \"pays/Fran\xe7ais.txt\"");
        assert!(!result.has_errors());
        assert_eq!(
            result.value.definitions[&Tag(*b"FRA")].country_file,
            b"pays/Fran\xe7ais.txt"
        );
    }

    #[test]
    fn country_tag_case_is_not_normalized() {
        let result = load_country_tags(b"ReB = rebels.txt\nENG = england.txt");
        assert!(!result.has_errors(), "{:?}", result.diagnostics);
        assert!(result.value.definitions.contains_key(&Tag(*b"ReB")));
        assert!(result.value.definitions.contains_key(&Tag(*b"ENG")));
    }

    #[test]
    fn country_definition_preserves_native_command_order() {
        let source = b"\
            color = { 10 20 30 }\n\
            template = \"common/countries/english_template.txt\"\n\
            monarchy = { 1 2 3 }\n\
            graphical_culture = european\n\
            party = {\n\
                name = \"Liberal Party\"\n\
                ideology = liberal\n\
                start_date = 1836.1.1\n\
                trade_policy = free_trade\n\
                trigger = { always = yes }\n\
            }\n\
            unit_names = {\n\
                infantry = { \"1st Army\" AB \"2nd Army\" }\n\
            }";
        let result = load_country_definition(source);
        assert!(!result.has_errors(), "{:?}", result.diagnostics);
        assert_eq!(result.value.unsupported_items, 0);
        assert_eq!(result.value.commands.len(), 6);

        assert!(matches!(
            result.value.commands[0],
            CountryDefinitionCommand::Color(CountryColor {
                value: 0x1e140a,
                ..
            })
        ));
        assert!(matches!(
            &result.value.commands[1],
            CountryDefinitionCommand::Template { path, .. }
                if path == b"common/countries/english_template.txt"
        ));
        assert!(matches!(
            &result.value.commands[2],
            CountryDefinitionCommand::GovernmentColor { government, color }
                if government == b"monarchy" && color.value == 0x030201
        ));
        assert!(matches!(
            &result.value.commands[3],
            CountryDefinitionCommand::GraphicalCulture { value, .. } if value == b"european"
        ));
        let CountryDefinitionCommand::Party(party) = &result.value.commands[4] else {
            panic!("expected party command");
        };
        assert_eq!(party.fields.len(), 4);
        assert!(party.source.starts_with(b"{"));
        assert!(party.source.ends_with(b"}"));
        assert_eq!(party.triggers.len(), 1);
        assert_eq!(party.triggers[0].source, b"{ always = yes }");
        assert_eq!(party.fields[0].key, b"name");
        assert_eq!(party.fields[0].value, b"Liberal Party");
        assert_eq!(party.fields[3].key, b"trade_policy");

        assert!(matches!(
            &result.value.commands[5],
            CountryDefinitionCommand::UnitNames { unit_type, names, source, .. }
                if unit_type == b"infantry"
                    && names == &vec![b"1st Army".to_vec(), b"2nd Army".to_vec()]
                    && source == b"{ \"1st Army\" AB \"2nd Army\" }"
        ));
    }

    #[test]
    fn malformed_country_definition_items_are_not_accepted_silently() {
        let result = load_country_definition(
            b"color = { blue 2 3 } party = { trigger = no } unit_names = { infantry = nope }",
        );
        assert!(result.has_errors());
        // The invalid unit-name entry is diagnosed and deliberately produces
        // no usable command for a future authoritative state-application
        // path.
        assert_eq!(result.value.commands.len(), 2);
        assert!(result
            .diagnostics
            .iter()
            .any(|item| item.message.contains("colour component")));
        assert!(result
            .diagnostics
            .iter()
            .any(|item| item.message.contains("trigger must be a group")));
        assert!(result
            .diagnostics
            .iter()
            .any(|item| item.message.contains("unit_names entry must be a group")));
    }

    #[test]
    fn country_history_applies_dated_scalars_in_source_order() {
        let result = load_country_history(
            b"capital = 12\n\
              culture = north_german\n\
              1836.1.2 = { prestige = 3.5 culture = south_german }\n\
              1837.1.1 = { remove_culture = north_german civilized = yes }\n\
              party_loyalty = { conservatives = 2 }",
            Date {
                year: 1836,
                month: 1,
                day: 2,
            },
        );
        assert!(!result.has_errors(), "{:?}", result.diagnostics);
        assert_eq!(result.value.capital, Some(12));
        assert_eq!(result.value.prestige, Some(3.5));
        assert!(result
            .value
            .accepted_cultures
            .contains(b"north_german".as_slice()));
        assert!(result
            .value
            .accepted_cultures
            .contains(b"south_german".as_slice()));
        assert_eq!(result.value.applied_date_blocks, 1);
        assert_eq!(result.value.skipped_future_blocks, 1);
        assert_eq!(result.value.unsupported_fields, 1);
    }

    #[test]
    fn country_history_keeps_direct_political_settings_from_active_dates() {
        let result = load_country_history(
            b"colonial_points = -3\n\
              nationalvalue = order\n\
              schools = traditional_academic\n\
              ruling_party = conservatives\n\
              1836.1.2 = { colonial_points = 9 nationalvalue = liberty ruling_party = liberals }\n\
              1837.1.1 = { schools = ignored_future_school }",
            Date {
                year: 1836,
                month: 1,
                day: 2,
            },
        );
        assert!(!result.has_errors(), "{:?}", result.diagnostics);
        assert_eq!(result.value.colonial_points, Some(9));
        assert_eq!(
            result.value.national_value.as_deref(),
            Some(b"liberty".as_slice())
        );
        assert_eq!(
            result.value.schools.as_deref(),
            Some(b"traditional_academic".as_slice())
        );
        assert_eq!(
            result.value.ruling_party.as_deref(),
            Some(b"liberals".as_slice())
        );
        assert_eq!(result.value.applied_date_blocks, 1);
        assert_eq!(result.value.skipped_future_blocks, 1);
        assert_eq!(result.value.unsupported_fields, 0);
    }

    #[test]
    fn pop_history_preserves_complete_root_entries_in_source_order() {
        let result = load_pop_history(
            b"1 = { craftsmen = { size = 10 } }\n\
              2 = { farmers = { size = 20 } }",
        );
        assert!(!result.has_errors(), "{:?}", result.diagnostics);
        assert_eq!(result.value.events.len(), 2);
        assert_eq!(result.value.events[0].line, 1);
        assert_eq!(
            result.value.events[0].source,
            b"1 = { craftsmen = { size = 10 } }"
        );
        assert_eq!(result.value.events[1].line, 2);
        assert_eq!(
            result.value.events[1].source,
            b"2 = { farmers = { size = 20 } }"
        );
    }
}
