build/doaxvv-fix.exe: src/doaxvv-fix.c Makefile
	mkdir -p build
	x86_64-w64-mingw32-gcc -std=c11 -O2 -Wall -Wextra -Werror -municode \
		src/doaxvv-fix.c -ladvapi32 -o build/doaxvv-fix.exe
