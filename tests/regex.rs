#![allow(dead_code)]
#[path = "../src/regex.rt"] mod regex;
use regex::*;

fn found(pattern: &str, text: &str) -> Option<Vec<String>> {
    let letters: Vec<char> = text.chars().collect();
    let regex = Regex::new(pattern, false).unwrap_or_else(|it| panic!("{}: {}", pattern, it));
    regex.find(&letters, 0).map(|it| groups(&letters, &it))
}
fn first(pattern: &str, text: &str) -> String { found(pattern, text).map_or("-".into(), |it| it[0].clone()) }

#[test]
fn usual_patterns() {
    for (pattern, text, wanted) in [
        ("abc", "xabcy", "abc"), ("a.c", "a\nc abc", "abc"), ("(?s)a.c", "a\nc", "a\nc"), ("a*", "aaa", "aaa"), ("a+?", "aaa", "a"),
        ("a{2}", "aaa", "aa"), ("a{2,}", "aaaa", "aaaa"), ("a{1,2}b", "aaab", "aab"), ("a{,2}", "a{,2}", "a{,2}"), ("x{a}", "x{a}", "x{a}"),
        ("cat|dog|bird", "a bird", "bird"), ("(cat|dog)s?", "dogs", "dogs"), ("a|b|", "c", ""), ("^b", "a\nb", "-"), ("(?m)^b$", "a\nb\nc", "b"),
        ("b$", "ab", "b"), ("\\bfoo\\b", "afoo foo", "foo"), ("\\w+@\\w+", "me: joe@home now", "joe@home"), ("[^ ]+", "  hey there", "hey"),
        ("[a-c-]+", "x-a-b", "-a-b"), ("[]a]+", "x]a", "]a"), ("[\\d.]+", "v1.2.3", "1.2.3"), ("(?i)HeLLo", "say hello", "hello"),
        ("(?i:h)ELLO", "HELLO", "HELLO"), ("(?i:h)ELLO", "hello", "-"), ("\\x41\\u0042", "xAB", "AB"), ("foo(?=bar)", "foobaz foobar", "foo"),
        ("foo(?!bar)", "foobar foobaz", "foo"), ("(?<=\\$)\\d+", "a 5 $42", "42"), ("(?<!\\$)\\b\\d+", "$42 17", "17"), ("(a+)+b", "aaab", "aaab"),
        ("(\\w)\\1", "hello", "ll"), ("(?<q>['\"]).*?\\k<q>", "say \"it's\" now", "\"it's\""), ("(?>a+)ab", "aaab", "-"), ("a++b", "aab", "aab"),
        ("a*+a", "aaa", "-"), ("\\Qa.b\\E+", "a.bbb", "a.bbb"), ("[[:alpha:]]+", "12ab3", "ab"), ("\\p{Lu}\\p{Ll}+", "der Mann", "Mann"),
        ("[a-z&&[^aeiou]]+", "aeixyz", "xyz"), ("(?x) a b # c", "ab", "ab"), ("()*a", "a", "a"), ("(a*)*b", "aab", "aab"),
        ("é+", "caféé", "éé"), ("(?:ab)+", "xababa", "abab"), ("a\\.b", "a.b", "a.b"), ("[\\]]", "]", "]"), ("\\/", "/", "/"),
    ] {
        assert_eq!(first(pattern, text), wanted, "{} in {:?}", pattern, text);
    }
}

#[test]
fn groups_are_right() {
    assert_eq!(found("^(\\w+)@([\\w.]+):.+%", "joe@a.b:~ %").unwrap(), ["joe@a.b:~ %", "joe", "a.b"]);
    assert_eq!(found("(a)|(b)", "b").unwrap(), ["b", "", "b"]);
    assert_eq!(found("((\\d)(\\d))+", "1234").unwrap(), ["1234", "34", "3", "4"]);
    assert_eq!(found("^([_a-zA-Z0-9+/.-]+):([0-9]+):[0-9]+: (?:error|warning):", "a/b.c:54:9: error: x").unwrap()[1..], ["a/b.c", "54"]);
    assert_eq!(Regex::new("(\\w+) (\\w+)", false).unwrap().replace("hello big world now", "$2 \\1"), "big hello now world");
    let letters: Vec<char> = "a1b22c333".chars().collect();
    assert_eq!(Regex::new("\\d+", false).unwrap().find_all(&letters, 99).len(), 3);
    assert_eq!(Regex::new("x*", false).unwrap().find_all(&letters, 99).len(), 10);
}

#[test]
fn bad_patterns_say_so() {
    for bad in ["(", ")", "[", "a**b(", "*a", "(?<n", "\\", "[z-a]", "a{5,2}", "(a{1000}){1000}", "\\k<no>", "(?z)", "[[:no:]]"] {
        assert!(Regex::new(bad, false).is_err(), "{}", bad);
    }
}

#[test]
fn it_never_hangs() {
    let started = std::time::Instant::now();
    assert_eq!(first("(a+)+$", &("a".repeat(40) + "b")), "-");
    assert_eq!(first("(a|aa)+$", &("a".repeat(60) + "b")), "-");
    assert!(started.elapsed().as_secs() < 2);
    // Random patterns and texts: nothing may panic.
    let mut seed = 88172645463325252u64;
    let mut next = move |most: usize| { seed ^= seed << 13; seed ^= seed >> 7; seed ^= seed << 17; (seed % most as u64) as usize };
    let parts = ["a", "b", ".", "*", "+", "?", "(", ")", "[", "]", "|", "^", "$", "\\b", "\\w", "(?:", "(?=", "(?<=", "(?>", "{2}", "{1,3}", "\\1", "-", "?+"];
    for _ in 0..60000 {
        let pattern: String = (0..1 + next(9)).map(|_| parts[next(parts.len())]).collect();
        let text: Vec<char> = (0..next(9)).map(|_| ['a', 'b', '\n', ' '][next(4)]).collect();
        if let Ok(regex) = Regex::new(&pattern, next(2) == 0) { regex.find_all(&text, 50); }
    }
}

#[test]
fn stars() {
    assert!(is_like("dev.a.com", "dev.*.com") && is_like("abc", "*") && is_like("", "*") && is_like("Vim", "v?m"));
    assert!(!is_like("dev.com", "dev.*.com") && !is_like("abc", "ab") && !is_like("ab", "abc"));
}
