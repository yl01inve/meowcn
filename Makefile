all:
	./build.sh

test: all
	python3 tests/run.py
	python3 tests/xkeys.py

.PHONY: all test
