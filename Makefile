CXX ?= g++
CXXFLAGS ?= -std=c++20 -O3 -march=native -Wall -Wextra -Wpedantic
CPPFLAGS ?= -Iinclude -Ibenchmarks
TESTS := public_api directional_shortcuts stability generic_types

.PHONY: bench test smoke clean clean-results help

bench:
	python3 benchmarks/run.py benchmarks/configs/production.json

test:
	mkdir -p build/make-tests
	@set -e; for test in $(TESTS); do \
		echo "Building and running $$test"; \
		$(CXX) $(CPPFLAGS) $(CXXFLAGS) "tests/$$test.cpp" -o "build/make-tests/$$test"; \
		"build/make-tests/$$test"; \
	done

smoke: test
	@echo "JesseSort public API smoke passed"

clean:
	rm -rf build .bench-build
	find tools benchmarks -name '*.o' -delete

clean-results:
	@if [ -d results ]; then \
		find results -mindepth 1 -maxdepth 1 -type d -name 'experiment_*' -exec rm -rf {} +; \
	fi

help:
	@echo "make bench   Run maintained 70-cell four-owner benchmark"
	@echo "make test    Compile and run all four correctness tests"
