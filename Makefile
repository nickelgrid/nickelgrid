NH_QT_MAJOR ?= 6
NICKELHOOK ?= NickelHook/
include $(patsubst %/,%,$(NICKELHOOK))/NickelHook.mk

override PKGCONF  += Qt$(NH_QT_MAJOR)Widgets Qt$(NH_QT_MAJOR)Sql $(if $(filter 6,$(NH_QT_MAJOR)),Qt6Qml)
override LIBRARY  := src/libnickelgrid.so
override SOURCES  += src/nickelgrid.cc src/lang.cc src/layouts.cc src/widgets/common.cc src/widgets/data.cc src/widgets/factory.cc src/widgets/time.cc src/widgets/progress.cc src/widgets/reading.cc src/widgets/notes.cc src/widgets/library.cc src/widgets/buttons.cc src/widgets/decor.cc src/books.cc src/actions.cc src/editor/session.cc src/editor/sheet_add.cc src/editor/sheet_options.cc src/editor/sheet_page.cc src/editor/sheet_look.cc src/look.cc src/safety.cc src/userwidgets.cc src/widgets/script.cc
override CFLAGS   += -Wall -Wextra -Werror -fvisibility=hidden
override CXXFLAGS += -Wall -Wextra -Werror -Wno-missing-field-initializers -fvisibility=hidden -fvisibility-inlines-hidden

ifeq ($(NH_QT_MAJOR),6)
override MOCS     += src/widgets/script.h
else
# Kobo software 4: Qt 5.2.1, GCC 4.9 and QuickJS (its folder in QUICKJS, built by build4.sh).
override SOURCES  += src/qt5/compat.cc src/qt5/jsengine.cc
override CPPFLAGS += -isystem $(QUICKJS)
override CXXFLAGS += -Isrc/qt5 -include src/qt5/compat.h
override LDFLAGS  += $(QUICKJS)/quickjs.o -lrt -lm
endif

# The languages are built into lang.cc.
src/lang.o: $(wildcard languages/*.json)

override SKIPCONFIGURE += strip
strip:
	$(STRIP) --strip-unneeded src/libnickelgrid.so
.PHONY: strip

include $(patsubst %/,%,$(NICKELHOOK))/NickelHook.mk

# NickelHook asks for C++11 with Qt 5; this needs 14.
override CXXFLAGS := $(patsubst -std=gnu++11,-std=gnu++1y,$(CXXFLAGS))
