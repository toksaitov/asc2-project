# Under the GNU General Public License v3 or later, as GCC is; see
# COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later
#
# Runs the tests of the Alm target of GCC, after `make` in the directory
# above: `make` runs them all, and `make md`, for one, a single test.
# `make finish` runs GDB and LLDB on GCC's code, and `make os` builds and
# runs the operating systems, which takes most of an hour; `make` leaves
# out both.

TESTS=notices tool smoke as md abi libgcc joint cfi

.PHONY: all finish os $(TESTS)
all: $(TESTS)

tool smoke as libgcc cfi:
	@sh $@.sh

md abi joint finish os:
	@sh $@/run.sh

# Each file of the target, of its build and of its tests names its license
# in its first lines, those of libgcc/ with the runtime exception.
notices:
	@cd .. && status=0; \
	for f in $$(find Makefile alm-gcc.patch alm-elf-tool.c gcc libgcc test -type f); do \
	    case $$f in \
	    libgcc/*) id='GPL-3.0-or-later WITH GCC-exception-3.1' ;; \
	    *) id='GPL-3.0-or-later' ;; \
	    esac; \
	    head -n 6 $$f | grep -Eq "SPDX-License-Identifier: $$id( |\$$)" || \
	        { echo "FAILED: notices ($$f)"; status=1; }; \
	done; \
	test $$status -eq 0 && echo "passed: notices"
