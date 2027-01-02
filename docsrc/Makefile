# Sphinx documentation build.
#
# The published site is built and deployed by .github/workflows/publish-docs.yml;
# nothing generated here is committed.
#
#   make html      build the user guide into _build/html/<language>
#   make check     compare the structure of the Japanese pages with the English ones
#   make site      assemble the whole site: docs/, the guide as ug/<language>/,
#                  the redirects of its old URLs and llms.txt
#   make preview   assemble the site and serve it on http://localhost:52880/ug/ja/
#                  so links between the languages and to the demos work too
#
# LANGS selects the languages. The published ones are set in publish-docs.yml.

LANGS         ?= en ja
SPHINXOPTS    ?=
SPHINXBUILD   ?= sphinx-build
BUILDDIR      = _build
SITEDIR       ?= $(BUILDDIR)/site

.PHONY: help html check site preview serve clean

help:
	@sed -n 's/^#   make/  make/p' Makefile

# -d keeps Sphinx's internal cache (.doctrees) out of the output: it embeds
# absolute build paths and has no place in the published site.
html:
	set -e; for l in $(LANGS); do \
	  UG_LANGS="$(LANGS)" $(SPHINXBUILD) -b html -d "$(BUILDDIR)/doctrees/$$l" $$l "$(BUILDDIR)/html/$$l" $(SPHINXOPTS) $(O); \
	done

check:
	python3 check_langs.py

site: html
	rm -rf "$(SITEDIR)"
	mkdir -p "$(SITEDIR)"
	cp -r ../docs/. "$(SITEDIR)/"
	rm -rf "$(SITEDIR)/ref" "$(SITEDIR)/ug"
	mkdir -p "$(SITEDIR)/ug"
	set -e; for l in $(LANGS); do cp -r "$(BUILDDIR)/html/$$l" "$(SITEDIR)/ug/$$l"; done
	python3 make_redirects.py "$(SITEDIR)"
	python3 make_llms.py "$(SITEDIR)"

preview: site
	python3 -m http.server --directory "$(SITEDIR)" 52880

serve: preview

clean:
	rm -rf $(BUILDDIR)
