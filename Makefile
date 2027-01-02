#
# make
# make all      -- build the cxx tool: tool/build/cxx
#
# make test     -- build the tool, and run all tests
#
# make manual   -- make the website with the manuals of all packages: tool/build/manual/index.html
#
# make check    -- build the tool, and check that it can build itself with the same result
#
# make publish  -- put the library packages into the local repository that ~/.cxx/config.toml names
#
# make install  -- install the tool to ~/.local/bin; BINDIR=... selects another directory
#
# make update   -- write the Ninja files in tool/bootstrap again, after source files were added,
#                  removed or renamed, or import something else
#
# make clean    -- remove build files; ~/.cxx stays
#
# Scripts do the work; docs/tool.md. What must be installed first: docs/toolchain.md.
#
BINDIR = $(HOME)/.local/bin
CXX_TOOL = $(CURDIR)/tool/build/cxx

export CXX_TOOL
# Ninja would warn that it cannot share the jobs of `make -j`, and the tests compare its output.
unexport MAKEFLAGS MFLAGS

.PHONY: all test manual check publish install update clean

all:
	tool/bootstrap/bootstrap.sh

# Only for targets that need some version of the tool, but not the newest.
$(CXX_TOOL):
	tool/bootstrap/bootstrap.sh

test: all
	tool/tests/e2e.sh
	packages/test.sh
	packages/test.sh --release
	packages/manuals.py
	tool/tests/start.py
	@# These mostly wait, so they run together.
	@status=0; pids=; \
	for script in tls/tests/interop.py tls/tests/server_interop.py http/tests/interop.py; do \
	    echo packages/$$script; packages/$$script & pids="$$pids $$!"; \
	done; \
	for pid in $$pids; do wait $$pid || status=1; done; exit $$status

manual:
	tool/make-manuals.py --preview tool/build/manual

check:
	tool/bootstrap/bootstrap.sh check

publish: $(CXX_TOOL)
	packages/publish.sh

# Does not build again, so that `sudo make install BINDIR=...` leaves no files of root here.
install: $(CXX_TOOL)
	mkdir -p "$(DESTDIR)$(BINDIR)"
	install -m 755 "$(CXX_TOOL)" "$(DESTDIR)$(BINDIR)/cxx"

update: $(CXX_TOOL)
	tool/bootstrap/update-bootstrap.sh

clean:
	rm -rf tool/build packages/*/build examples/*/build
