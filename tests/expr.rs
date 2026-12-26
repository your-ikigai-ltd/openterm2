#![allow(dead_code)]
#[path = "../src/json.rt"] mod json;
#[path = "../src/expr.rt"] mod expr;
use expr::*;
use json::Json::{self, *};

struct Here { called: Vec<String> }
impl Context for Here {
    fn variable(&self, path: &str) -> Option<Json> {
        Some(match path {
            "name" => "zsh".into(), "rows" => 24.into(), "columns" => 80.into(), "user.count" => "41".into(), "user.env" => "prod".into(),
            "matches" => List(vec!["a b".into(), "a".into()]), "hostname" => "web.a.b".into(), _ => return None,
        })
    }
    fn call(&mut self, name: &str, arguments: &[(String, Json)]) -> Result<Json, String> {
        self.called.push(name.into());
        match name {
            "add" => Ok(Number(arguments.iter().map(|it| it.1.as_number().unwrap()).sum())),
            "cat" => Ok(Text(arguments.iter().map(|it| it.1.plain()).collect())),
            _ => Err("there is no such function".into()),
        }
    }
}
fn filled(text: &str) -> String { fill(text, &mut Here { called: vec![] }) }

#[test]
fn strings() {
    for (source, wanted) in [
        ("plain", "plain"), ("\\(name) on \\(hostname)", "zsh on web.a.b"), ("\\(rows * columns) cells", "1920 cells"),
        ("\\(user.env == \"prod\" ? \"PRODUCTION\" : \"dev\")", "PRODUCTION"), ("[\\(user.no)]", "[]"), ("\\(user.count + 1)", "42"),
        ("\\(add(x: 2, y: 3))", "5"), ("\\(cat(x: \"Lorem \\(cat(x: \"ipsum \", y: \"dolor\")) sit \", y: \"amet\"))", "Lorem ipsum dolor sit amet"),
        ("\\(matches[1])/\\(matches[9])", "a/"), ("\\(user.no? == null ? \"no branch\" : user.no)", "no branch"), ("a\\tb\\\\(x)", "a\tb\\(x)"),
        ("\\(1 + 2 * 3 - 4 / 2)", "5"), ("\\(-(2 + 3))", "-5"), ("\\(!0 && 1 < 2)", "1"), ("\\(1.5 + 1)", "2.5"), ("\\u0041\\/\\e", "A/\x1b"),
        ("\\(rows > 10 ? \"tall\" : \"low\")", "tall"), ("\\(broken((x) and \\(name)", " and zsh"), ("\\(\"a\" < \"b\")", "1"), ("\\d stays", "\\d stays"),
    ] {
        assert_eq!(filled(source), wanted, "{}", source);
    }
    assert_eq!(Template::new("\\(user.typo)!").text(&mut Here { called: vec![] }, Missing::Told), "[undef: user.typo]!");
    assert!(Template::new("\\(user.typo)").exact(&mut Here { called: vec![] }).is_err());
    assert!(Template::new("a b").is_plain() && !Template::new("\\(a)").is_plain());
}

#[test]
fn calls() {
    let mut here = Here { called: vec![] };
    assert_eq!(evaluate("add(x: 1, y: 2); cat(a: name, b: \"!\")", &mut here), Ok("zsh!".into()));
    assert_eq!(here.called, ["add", "cat"]);
    assert_eq!(evaluate("cat(v: &user.x, w: [1, 2])", &mut here), Ok("user.x[1,2]".into()));
    for bad in ["", "1 +", "f(1)", "f(x 1)", "(1", "\"a\" + 1", "1 2", "[1", "\"a", "a b", "1 / 0", "no", "?", "&", "name ? 1 : 2"] {
        assert!(evaluate(bad, &mut here).is_err(), "{}", bad);
    }
}

#[test]
fn reads_and_writes_json() {
    let text = "{\"a\":[1,2.5,-3e2,true,false,null],\"b\":{\"c\":\"é\\n\\u0001\\\"\"}}";
    let value = Json::read(text).unwrap();
    assert_eq!(value.write(), text.replace("-3e2", "-300"));
    assert_eq!(Json::read(&value.write_pretty()).unwrap(), value);
    assert_eq!(Json::read("\"\\ud83d\\ude00\"").unwrap().plain(), "😀");
    assert_eq!(Json::read("{\"Profiles\": [ {\"Name\": \"x\",}, ] } // note").unwrap().get("Profiles").unwrap().items().len(), 1);
    for bad in ["", "{", "[1", "{\"a\"}", "\"a", "tru", "1 2", "{a:1}", "[1 2]", "\"\\u12\""] { assert!(Json::read(bad).is_none(), "{}", bad); }
    let plist = "<?xml version=\"1.0\"?><plist version=\"1.0\"><dict><key>Name</key><string>A &amp; B</string><key>On</key><true/>\
        <key>L</key><array><integer>1</integer><real>2.5</real><string/></array><key>D</key><dict/></dict></plist>";
    assert_eq!(Json::read_any(plist).unwrap().write(), "{\"Name\":\"A & B\",\"On\":true,\"L\":[1,2.5,\"\"],\"D\":{}}");
}

#[test]
fn noise_is_harmless() {
    let mut seed = 88172645463325252u64;
    let mut next = move |most: usize| { seed ^= seed << 13; seed ^= seed >> 7; seed ^= seed << 17; (seed % most as u64) as usize };
    let parts = ["\\(", ")", "(", "\"", "name", "?", ":", "[", "]", "1", "+", "-", "!", "&&", ",", "&", ".", "x:", "\\", "\\u", "é", "{", "}", "null", "e"];
    for _ in 0..100000 {
        let text: String = (0..next(10)).map(|_| parts[next(parts.len())]).collect();
        filled(&text);
        let _ = evaluate(&text, &mut Here { called: vec![] });
        let _ = Json::read_any(&text);
        let _ = Json::read_any(&format!("<plist><{}>{}", ["dict", "array", "string", "integer"][next(4)], text));
    }
}
