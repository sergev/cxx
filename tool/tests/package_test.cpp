#include "package.hpp"
#include "temporary.hpp"
#include "test.hpp"

TEST(source_files) {
    Temporary t;
    CHECK_EQUAL(find_sources(t.dir).error().message,
                "the package has no src/lib.cppm and no src/main.cpp");
    t.write("src/main.cpp", "");
    t.write("src/notes.txt", "");
    CHECK(find_sources(t.dir)->size() == 1);

    t.write("src/net/tcp.cppm", "");
    CHECK_EQUAL(find_sources(t.dir).error().file, t.dir + "/src/net/tcp.cppm");

    t.write("src/lib.cppm", "");
    t.write("src/a.cpp", "");
    auto sources = find_sources(t.dir);
    CHECK(sources && sources->size() == 4);
    CHECK((*sources)[0].kind == SourceKind::implementation);
    CHECK((*sources)[1].kind == SourceKind::library);
    CHECK((*sources)[2].kind == SourceKind::program);
    CHECK((*sources)[3].kind == SourceKind::partition);
    CHECK_EQUAL((*sources)[3].path, "src/net/tcp.cppm");
}
