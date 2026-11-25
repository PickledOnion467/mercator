//! Rust replacement for token_generator::internal_next in Project Alice v1.1.4.
//!
//! Compatibility target: src/parsing/parsers.cpp, tag v1.1.4. This is a *byte*
//! tokenizer, not a UTF-8 parser: Victoria II uses legacy encodings in files.
//! Token kinds and line counting intentionally match the original, including
//! the unusual handling of a newline that terminates an unterminated quote.

#[repr(u32)]
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum TokenKind {
    Identifier = 0,
    QuotedString = 1,
    SpecialIdentifier = 2,
    Brace = 3, // Present in the original enum, but never produced by this lexer.
    OpenBrace = 4,
    CloseBrace = 5,
    Unknown = 6,
}

/// All offsets are relative to the start of the passed buffer, not pointers.
/// next_offset may equal len + 1 for an unterminated quoted string. That is
/// intentional: the original C++ advances past the terminal byte or file end.
#[repr(C)]
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct LexResult {
    pub start: usize,
    pub length: usize,
    pub next_offset: usize,
    pub line: i32,
    pub kind: TokenKind,
}

#[inline]
fn is_ignorable(c: u8) -> bool {
    matches!(c, b' ' | b'\r' | b'\x0c' | b'\n' | b'\t' | b',' | b';')
}

#[inline]
fn is_special(c: u8) -> bool {
    matches!(c, b'!' | b'=' | b'<' | b'>')
}

#[inline]
fn is_breaking(c: u8) -> bool {
    is_ignorable(c) || matches!(c, b'{' | b'}' | b'#') || is_special(c)
}

#[inline]
fn increment_line(c: u8, line: &mut i32) {
    if c == b'\n' {
        *line = line.wrapping_add(1);
    }
}

#[inline]
fn result(
    start: usize,
    length: usize,
    next_offset: usize,
    line: i32,
    kind: TokenKind,
) -> LexResult {
    LexResult {
        start,
        length,
        next_offset,
        line,
        kind,
    }
}

/// Equivalent to one `token_generator::internal_next` call from Alice v1.1.4.
/// Returns byte spans pointing into `data` and the cursor position for the next call.
/// Line numbering starts at 1 when called on a new document.
pub fn next_token(data: &[u8], offset: usize, mut line: i32) -> LexResult {
    let n = data.len();
    if offset >= n {
        return result(n, 0, offset, line, TokenKind::Unknown);
    }

    let mut pos = offset;
    loop {
        // advance_position_to_non_whitespace / _non_comment in parsers.cpp
        while pos < n && is_ignorable(data[pos]) {
            increment_line(data[pos], &mut line);
            pos += 1;
        }
        if pos < n && data[pos] == b'#' {
            while pos < n && !matches!(data[pos], b'\n' | b'\r') {
                pos += 1;
            }
            while pos < n && matches!(data[pos], b'\n' | b'\r') {
                increment_line(data[pos], &mut line);
                pos += 1;
            }
            continue;
        }
        break;
    }
    if pos >= n {
        return result(n, 0, n, line, TokenKind::Unknown);
    }

    match data[pos] {
        b'{' => result(pos, 1, pos + 1, line, TokenKind::OpenBrace),
        b'}' => result(pos, 1, pos + 1, line, TokenKind::CloseBrace),
        b'\'' | b'"' => {
            let quote = data[pos];
            let mut end = pos + 1;
            while end < n && !matches!(data[end], b'\r' | b'\n') && data[end] != quote {
                end += 1;
            }
            // Original C++ adds 1 even if the closing quote is missing.
            result(
                pos + 1,
                end - (pos + 1),
                end + 1,
                line,
                TokenKind::QuotedString,
            )
        }
        b'=' | b'<' | b'>' | b'!'
            if pos + 1 < n
                && matches!(
                    (data[pos], data[pos + 1]),
                    (b'=', b'=') | (b'<', b'=') | (b'>', b'=') | (b'<', b'>') | (b'!', b'=')
                ) =>
        {
            result(pos, 2, pos + 2, line, TokenKind::SpecialIdentifier)
        }
        b'=' | b'<' | b'>' => result(pos, 1, pos + 1, line, TokenKind::SpecialIdentifier),
        _ => {
            // Notice that a lone '!' becomes an identifier in v1.1.4.
            let mut end = pos + 1;
            while end < n && !is_breaking(data[end]) {
                increment_line(data[end], &mut line);
                end += 1;
            }
            result(pos, end - pos, end, line, TokenKind::Identifier)
        }
    }
}

/// The native C entrypoint used only when ALICE_USE_RUST_LEXER is enabled.
///
/// # Safety
/// `data` must refer to at least `length` readable bytes while this call runs,
/// or be null if length is zero. `offset` is measured in bytes into that buffer.
/// The function does not store or return any borrowed pointers.
#[no_mangle]
pub unsafe extern "C" fn alice_lex_next(
    data: *const u8,
    length: usize,
    offset: usize,
    line: i32,
) -> LexResult {
    if length == 0 || data.is_null() {
        return result(0, 0, offset, line, TokenKind::Unknown);
    }
    // SAFETY: caller's contract guarantees pointer validity and length.
    let bytes = unsafe { std::slice::from_raw_parts(data, length) };
    next_token(bytes, offset, line)
}

/// The same sequence that the C++ generator's get() produces.
pub fn tokenize(input: &[u8]) -> Vec<LexResult> {
    let mut offset = 0;
    let mut line = 1;
    let mut tokens = Vec::new();
    loop {
        let token = next_token(input, offset, line);
        offset = token.next_offset;
        line = token.line;
        if token.kind == TokenKind::Unknown {
            break;
        }
        tokens.push(token);
    }
    tokens
}

#[cfg(test)]
mod tests {
    use super::*;

    fn rendered(src: &[u8]) -> Vec<(TokenKind, i32, Vec<u8>)> {
        tokenize(src)
            .into_iter()
            .map(|t| (t.kind, t.line, src[t.start..t.start + t.length].to_vec()))
            .collect()
    }

    #[test]
    fn mixed_victoria_syntax() {
        use TokenKind::*;
        let actual = rendered(b"# title\r\nowner = \"United Kingdom\"\nflag = { yes != no }\n");
        assert_eq!(
            actual,
            vec![
                (Identifier, 2, b"owner".to_vec()),
                (SpecialIdentifier, 2, b"=".to_vec()),
                (QuotedString, 2, b"United Kingdom".to_vec()),
                (Identifier, 3, b"flag".to_vec()),
                (SpecialIdentifier, 3, b"=".to_vec()),
                (OpenBrace, 3, b"{".to_vec()),
                (Identifier, 3, b"yes".to_vec()),
                (SpecialIdentifier, 3, b"!=".to_vec()),
                (Identifier, 3, b"no".to_vec()),
                (CloseBrace, 3, b"}".to_vec()),
            ]
        );
    }

    #[test]
    fn all_association_operators() {
        use TokenKind::*;
        let actual = rendered(b"== <= >= <> != < > = ! !x");
        let content: Vec<_> = actual.iter().map(|(_, _, s)| s.as_slice()).collect();
        assert_eq!(
            content,
            [
                b"==".as_slice(),
                b"<=",
                b">=",
                b"<>",
                b"!=",
                b"<",
                b">",
                b"=",
                b"!",
                b"!x"
            ]
        );
        assert_eq!(actual[8].0, Identifier);
        for t in &actual[..8] {
            assert_eq!(t.0, SpecialIdentifier);
        }
    }

    #[test]
    fn embedded_bytes_and_delimiters() {
        let t = rendered(b"name=\xff\xe9;list,other{value}# end\nnext");
        assert_eq!(t[2].2, vec![0xff, 0xe9]);
        assert_eq!(t[3].2, b"list");
        assert_eq!(t[4].2, b"other");
        assert_eq!(t.last().unwrap().1, 2);
    }

    #[test]
    fn newline_ended_quoted_string_keeps_legacy_line_semantics() {
        let t = rendered(b"key = \"no close\nother = 1");
        assert_eq!(t[2].2, b"no close");
        // The C++ tokenizer consumes the newline *without* counting it here.
        assert_eq!(t[3].1, 1);
    }

    #[test]
    fn empty_string_and_unterminated_end_of_file() {
        let t = rendered(b"x='' y=\"broken");
        assert_eq!(t[2].2, b"");
        assert_eq!(t.last().unwrap().2, b"broken");
        // `rendered` returns tuples; use the actual LexResult for cursor checks.
        let tokens = tokenize(b"x='' y=\"broken");
        assert_eq!(
            tokens.last().unwrap().next_offset,
            b"x='' y=\"broken".len() + 1
        );
    }

    #[test]
    fn comments_and_line_endings() {
        let t = rendered(b"# comment\r\n\n# second\rf = 3\r\ng=4");
        assert_eq!(t[0].1, 3);
        assert_eq!(t[3].1, 4);
    }

    #[test]
    fn empty_input_and_ffi_null() {
        assert!(tokenize(b"").is_empty());
        let actual = unsafe { alice_lex_next(std::ptr::null(), 0, 0, 1) };
        assert_eq!(actual.kind, TokenKind::Unknown);
    }
}
