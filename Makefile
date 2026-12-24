all:
	./build.sh
cross:
	./build-all.sh
release:
	./release.sh
test: all
	./daya tests/test.dya
clean:
	rm -rf daya runtimes dist
