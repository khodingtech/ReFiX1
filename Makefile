ZIG ?= zig
export ZIG_GLOBAL_CACHE_DIR ?= /tmp/refix-zig-cache
ReFiX1.exe: main.c telemetry.h power.h split.h installer.h setup_usb.h core.h app.rc app.manifest pixel.h actions.bmp panel.bmp pixel.ico
	$(ZIG) cc -target x86_64-windows-gnu -Os -s -Wall -Werror -municode -Wl,--subsystem,windows main.c app.rc -ladvapi32 -lvirtdisk -lgdi32 -lcomdlg32 -lcomctl32 -lbcrypt -o $@
test: test.c core.h installer_test.c installer.h
	cc -Wall -Werror -O2 test.c -o /tmp/refix-test
	/tmp/refix-test
	cc -Wall -Werror -O2 installer_test.c -o /tmp/refix-install-test
	/tmp/refix-install-test
.PHONY: test
