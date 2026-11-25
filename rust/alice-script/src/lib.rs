//! Phase 2: a generic syntax tree for Victoria II / Project Alice scripts.
//!
//! Based on the four item types documented in Project Alice v1.1.4's
//! `docs/parser_generator.md`: association values, association groups, free
//! values, and free groups. This does not replace the generated, typed C++
//! file parsers yet. It is a general-purpose, byte-preserving intermediate
//! representation on which those typed parsers can later be rebuilt.
//!
//! Strings are deliberately **not** converted to UTF-8. Script files may
//! contain legacy-encoded text, and the Phase 1 lexer exposes original byte
//! ranges. A `Span` indexes into the caller's original byte buffer.

use alice_lexer::{tokenize, LexResult, TokenKind};

/// A byte range in the original file. Quoted values exclude the quote bytes,
/// matching the original Alice tokenizer's `token_and_type.content`.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Span {
    pub start: usize,
    pub length: usize,
    pub line: i32,
    pub quoted: bool,
}

impl Span {
    #[inline]
    pub fn end(self) -> usize {
        self.start + self.length
    }

    /// Extract the exact original bytes without assuming a text encoding.
    #[inline]
    pub fn bytes(self, input: &[u8]) -> &[u8] {
        &input[self.start..self.end()]
    }
}

impl From<LexResult> for Span {
    fn from(t: LexResult) -> Self {
        Self {
            start: t.start,
            length: t.length,
            line: t.line,
            quoted: t.kind == TokenKind::QuotedString,
        }
    }
}

/// Corresponds to Project Alice's `association_type`. A single `=` differs
/// from `==`, as it does in `src/parsing/parsers.cpp`.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Association {
    EqDefault,
    Eq,
    Lt,
    Le,
    Gt,
    Ge,
    Ne,
}

impl Association {
    fn from_bytes(raw: &[u8]) -> Option<Self> {
        match raw {
            b"=" => Some(Self::EqDefault),
            b"==" => Some(Self::Eq),
            b"<" => Some(Self::Lt),
            b"<=" => Some(Self::Le),
            b">" => Some(Self::Gt),
            b">=" => Some(Self::Ge),
            b"!=" | b"<>" => Some(Self::Ne),
            _ => None,
        }
    }
}

/// Values can be plain atoms, nested brace-delimited groups, or absent due
/// to malformed input. A group holds its opening/closing brace positions;
/// its children are entries with `parent == Some(group_id)`.
#[derive(Clone, Debug, PartialEq, Eq)]
pub enum Value {
    Atom(Span),
    Group { open: Span, close: Option<Span> },
    Missing,
}

/// A single Paradox script item. `key: None` identifies a free value or a
/// free group. All node indices are stable throughout the parse.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Entry {
    pub parent: Option<usize>,
    pub key: Option<Span>,
    pub association: Option<Association>,
    pub association_span: Option<Span>,
    pub value: Value,
}

impl Entry {
    pub fn is_group(&self) -> bool {
        matches!(self.value, Value::Group { .. })
    }

    pub fn is_free(&self) -> bool {
        self.key.is_none()
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum IssueKind {
    UnexpectedCloseBrace,
    UnexpectedOperator,
    MissingValue,
    UnclosedGroup,
    UnexpectedToken,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Issue {
    pub kind: IssueKind,
    pub line: i32,
    pub byte_offset: usize,
}

/// A flat arena avoids recursive parser stack growth on very deeply nested
/// game/mod files. `parent` links preserve the hierarchy and original order.
#[derive(Clone, Debug, Default)]
pub struct Document {
    pub entries: Vec<Entry>,
    pub issues: Vec<Issue>,
}

impl Document {
    /// Enumerate root items or a given group's immediate children.
    /// This scans the flat entry arena; use an index for heavy repeated queries.
    pub fn children_of(&self, parent: Option<usize>) -> impl Iterator<Item = (usize, &Entry)> + '_ {
        self.entries
            .iter()
            .enumerate()
            .filter(move |(_, e)| e.parent == parent)
    }

    pub fn group_count(&self) -> usize {
        self.entries.iter().filter(|e| e.is_group()).count()
    }
}

#[inline]
fn issue(issues: &mut Vec<Issue>, kind: IssueKind, token: LexResult) {
    issues.push(Issue {
        kind,
        line: token.line,
        byte_offset: token.start,
    });
}

/// Parse arbitrary file bytes into a Paradox script tree.
///
/// This is intentionally error tolerant: unmatched braces, invalid operators
/// and missing values become diagnostics. Valid subsequent entries are still
/// retained. It never interprets game-specific keys or value types.
pub fn parse_bytes(input: &[u8]) -> Document {
    let tokens = tokenize(input);
    let mut doc = Document::default();
    // Group entry indices, from outermost to innermost.
    let mut stack: Vec<usize> = Vec::new();
    let mut i = 0;

    while i < tokens.len() {
        let token = tokens[i];
        match token.kind {
            TokenKind::CloseBrace => {
                if let Some(id) = stack.pop() {
                    if let Value::Group { ref mut close, .. } = doc.entries[id].value {
                        *close = Some(token.into());
                    }
                } else {
                    issue(&mut doc.issues, IssueKind::UnexpectedCloseBrace, token);
                }
                i += 1;
            }
            TokenKind::OpenBrace => {
                let id = doc.entries.len();
                doc.entries.push(Entry {
                    parent: stack.last().copied(),
                    key: None,
                    association: None,
                    association_span: None,
                    value: Value::Group {
                        open: token.into(),
                        close: None,
                    },
                });
                stack.push(id);
                i += 1;
            }
            TokenKind::Identifier | TokenKind::QuotedString => {
                let parent = stack.last().copied();
                // An ordinary atom may be a free value or the key of an
                // association. The original grammar permits both.
                if let Some(operator) = tokens
                    .get(i + 1)
                    .copied()
                    .filter(|t| t.kind == TokenKind::SpecialIdentifier)
                {
                    if let Some(association) = Association::from_bytes(
                        &input[operator.start..operator.start + operator.length],
                    ) {
                        let rhs = tokens.get(i + 2).copied();
                        match rhs.map(|t| t.kind) {
                            Some(TokenKind::Identifier | TokenKind::QuotedString) => {
                                doc.entries.push(Entry {
                                    parent,
                                    key: Some(token.into()),
                                    association: Some(association),
                                    association_span: Some(operator.into()),
                                    value: Value::Atom(rhs.expect("checked above").into()),
                                });
                                i += 3;
                            }
                            Some(TokenKind::OpenBrace) => {
                                let id = doc.entries.len();
                                doc.entries.push(Entry {
                                    parent,
                                    key: Some(token.into()),
                                    association: Some(association),
                                    association_span: Some(operator.into()),
                                    value: Value::Group {
                                        open: rhs.expect("checked above").into(),
                                        close: None,
                                    },
                                });
                                stack.push(id);
                                i += 3;
                            }
                            _ => {
                                doc.entries.push(Entry {
                                    parent,
                                    key: Some(token.into()),
                                    association: Some(association),
                                    association_span: Some(operator.into()),
                                    value: Value::Missing,
                                });
                                issue(&mut doc.issues, IssueKind::MissingValue, operator);
                                // Do not consume a closing brace or another
                                // operator; let the main loop diagnose it.
                                i += 2;
                            }
                        }
                        continue;
                    }
                    // This branch should not be reachable with the v1.1.4
                    // lexer, but avoids silently dropping future operators.
                    issue(&mut doc.issues, IssueKind::UnexpectedOperator, operator);
                }
                doc.entries.push(Entry {
                    parent,
                    key: None,
                    association: None,
                    association_span: None,
                    value: Value::Atom(token.into()),
                });
                i += 1;
            }
            TokenKind::SpecialIdentifier => {
                issue(&mut doc.issues, IssueKind::UnexpectedOperator, token);
                i += 1;
            }
            TokenKind::Brace | TokenKind::Unknown => {
                issue(&mut doc.issues, IssueKind::UnexpectedToken, token);
                i += 1;
            }
        }
    }

    // Preserve incomplete groups in the arena and report their opening lines.
    for id in stack {
        if let Value::Group { open, .. } = doc.entries[id].value {
            doc.issues.push(Issue {
                kind: IssueKind::UnclosedGroup,
                line: open.line,
                byte_offset: open.start,
            });
        }
    }
    doc
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn nested_groups_and_values() {
        let bytes = b"country = { tag = \"ENG\" capital = 300\n reforms = { vote = yes } }";
        let doc = parse_bytes(bytes);
        assert!(doc.issues.is_empty(), "{:?}", doc.issues);
        assert_eq!(doc.entries.len(), 5);
        assert_eq!(doc.group_count(), 2);
        let country = &doc.entries[0];
        assert_eq!(country.key.unwrap().bytes(bytes), b"country");
        assert_eq!(country.association, Some(Association::EqDefault));
        assert!(country.is_group());
        let children: Vec<_> = doc.children_of(Some(0)).map(|(id, _)| id).collect();
        assert_eq!(children, vec![1, 2, 3]);
        assert_eq!(doc.entries[1].key.unwrap().bytes(bytes), b"tag");
        assert_eq!(doc.entries[1].parent, Some(0));
        match doc.entries[1].value {
            Value::Atom(span) => {
                assert!(span.quoted);
                assert_eq!(span.bytes(bytes), b"ENG");
            }
            _ => panic!("expected quoted atom"),
        }
        assert_eq!(doc.entries[4].parent, Some(3));
        assert!(matches!(
            doc.entries[0].value,
            Value::Group { close: Some(_), .. }
        ));
    }

    #[test]
    fn free_items_are_preserved() {
        let bytes = b"colors = { red green { blue yellow } }";
        let doc = parse_bytes(bytes);
        assert!(doc.issues.is_empty(), "{:?}", doc.issues);
        assert_eq!(doc.entries.len(), 6);
        assert_eq!(
            doc.entries[1].value,
            Value::Atom(Span {
                start: 11,
                length: 3,
                line: 1,
                quoted: false
            })
        );
        assert!(doc.entries[1].is_free());
        assert!(doc.entries[3].is_free());
        assert!(doc.entries[3].is_group());
        assert_eq!(doc.entries[4].parent, Some(3));
        assert_eq!(doc.entries[5].parent, Some(3));
    }

    #[test]
    fn every_association_type_is_distinct() {
        let src = b"a = b c == d e < f g <= h i > j k >= l m <> n o != p";
        let doc = parse_bytes(src);
        assert!(doc.issues.is_empty(), "{:?}", doc.issues);
        let assocs: Vec<_> = doc.entries.iter().map(|e| e.association.unwrap()).collect();
        assert_eq!(
            assocs,
            vec![
                Association::EqDefault,
                Association::Eq,
                Association::Lt,
                Association::Le,
                Association::Gt,
                Association::Ge,
                Association::Ne,
                Association::Ne,
            ]
        );
    }

    #[test]
    fn binary_bytes_stay_unchanged() {
        let src = b"name = \"\xff\xe9\"";
        let doc = parse_bytes(src);
        assert!(doc.issues.is_empty());
        assert_eq!(doc.entries.len(), 1);
        match doc.entries[0].value {
            Value::Atom(span) => assert_eq!(span.bytes(src), &[0xff, 0xe9]),
            _ => panic!("expected scalar"),
        }
    }

    #[test]
    fn malformed_input_does_not_halt_parsing() {
        let src = b"a = } b = { c = } d = good }";
        let doc = parse_bytes(src);
        assert_eq!(doc.issues.len(), 4, "{:?}", doc.issues);
        assert_eq!(doc.issues[0].kind, IssueKind::MissingValue);
        assert_eq!(doc.issues[1].kind, IssueKind::UnexpectedCloseBrace);
        assert_eq!(doc.issues[2].kind, IssueKind::MissingValue);
        assert_eq!(doc.issues[3].kind, IssueKind::UnexpectedCloseBrace);
        assert!(doc
            .entries
            .iter()
            .any(|e| e.key.map(|k| k.bytes(src)) == Some(b"d".as_slice())));
    }

    #[test]
    fn report_unclosed_groups() {
        let doc = parse_bytes(b"a={ b={ c=1");
        assert_eq!(doc.group_count(), 2);
        assert_eq!(
            doc.issues
                .iter()
                .filter(|i| i.kind == IssueKind::UnclosedGroup)
                .count(),
            2
        );
    }

    #[test]
    fn deep_nesting_does_not_recurse() {
        let mut bytes = Vec::new();
        for _ in 0..1000 {
            bytes.extend_from_slice(b"a={");
        }
        bytes.extend_from_slice(b"ok=yes");
        bytes.extend(std::iter::repeat_n(b'}', 1000));
        let doc = parse_bytes(&bytes);
        assert!(doc.issues.is_empty(), "{:?}", doc.issues);
        assert_eq!(doc.entries.len(), 1001);
        assert_eq!(doc.entries.last().unwrap().parent, Some(999));
    }
}
