NAME := lgl-games-launcher
VERSION := $(shell git show HEAD:packaging/$(NAME).spec | sed -n 's/^Version:[[:space:]]*//p' | head -1)
TOP := /tmp/opencode/lgl-games-launcher-rpmbuild
SOURCES := $(TOP)/SOURCES
SPECS := $(TOP)/SPECS
RESULT := $(CURDIR)/result

.PHONY: all archive srpm rpm clean

all: rpm

archive:
	@status="$$(git status --porcelain --untracked-files=normal)"; \
	if [ -n "$$status" ]; then \
		echo "error: release archive requires a clean working tree; commit or remove tracked and untracked changes" >&2; \
		printf '%s\n' "$$status" >&2; \
		exit 1; \
	fi
	mkdir -p $(SOURCES) $(SPECS) $(RESULT)
	git archive --format=tar.gz --prefix=$(NAME)-$(VERSION)/ \
		-o $(SOURCES)/$(NAME)-$(VERSION).tar.gz.tmp HEAD
	mv $(SOURCES)/$(NAME)-$(VERSION).tar.gz.tmp $(SOURCES)/$(NAME)-$(VERSION).tar.gz
	git show HEAD:packaging/$(NAME).spec > $(SPECS)/$(NAME).spec.tmp
	mv $(SPECS)/$(NAME).spec.tmp $(SPECS)/$(NAME).spec

srpm: archive
	rpmbuild -bs $(SPECS)/$(NAME).spec --define "_topdir $(TOP)"
	mkdir -p $(RESULT)
	cp $(TOP)/SRPMS/$(NAME)-$(VERSION)-*.src.rpm $(RESULT)/

rpm: srpm
	rpmbuild -bb $(SPECS)/$(NAME).spec --define "_topdir $(TOP)"
	mkdir -p $(RESULT)
	cp $(TOP)/RPMS/*/$(NAME)-$(VERSION)-*.rpm $(RESULT)/
	cp $(SOURCES)/$(NAME)-$(VERSION).tar.gz $(RESULT)/

clean:
	rm -rf $(TOP) $(RESULT)
