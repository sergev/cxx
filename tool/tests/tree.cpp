import core;
import cxx;
import test;
import text;

using namespace cxx;

static Package package(Str text, Str label) {
    return {.directory = text::concat("/work/", label),
            .manifest = *parse_manifest(text, "cxx.toml"),
            .label = String(label)};
}

static Vec<Package> packages() {
    Vec<Package> result;
    result.push(package(R"([package]
name = "low"
version = "0.1.2"
)", "low-0.1.2"));
    result.push(package(R"([package]
name = "mid"
version = "0.1.0"
[dependencies]
low = "0.1.2"
)", "mid-0.1.0"));
    result.push(package(R"([package]
name = "check"
version = "1.0.0"
[dependencies]
mid = { git = "https://example.com/mid", tag = "v1" }
)", "check-1.0.0"));
    result.push(package(R"([package]
name = "app"
version = "2.0.0"
[dependencies]
mid = { git = "https://example.com/mid", tag = "v1" }
low = "0.1"
[dev-dependencies]
check = "1.0"
)", ""));
    return result;
}

static test::Case tree{"format_tree", [] {
    test::equal(format_tree(packages()), R"(app 2.0.0
├── mid 0.1.0 (https://example.com/mid)
│   └── low 0.1.2
├── low 0.1.2 (asks for 0.1)
└── check 1.0.0 (for tests)
    └── mid 0.1.0 (https://example.com/mid, see above)
)");
}};

static test::Case users{"format_users", [] {
    test::equal(format_users(packages(), "low"), R"(low 0.1.2
├── mid 0.1.0 (asks for 0.1.2)
│   ├── check 1.0.0
│   │   └── app 2.0.0 (asks for 1.0, for tests)
│   └── app 2.0.0
└── app 2.0.0 (asks for 0.1)
)");
    test::equal(format_users(packages(), "other"), "");
}};
