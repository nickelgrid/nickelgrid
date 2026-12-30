NH_QT_MAJOR ?= 6
NICKELHOOK ?= NickelHook/
include $(patsubst %/,%,$(NICKELHOOK))/NickelHook.mk

override PKGCONF  += Qt$(NH_QT_MAJOR)Widgets Qt$(NH_QT_MAJOR)Sql
override LIBRARY  := src/libnickelgrid.so
override SOURCES  += src/nickelgrid.cc src/lang.cc src/layouts.cc src/widgets/common.cc src/widgets/data.cc src/widgets/kobalt.cc src/widgets/factory.cc src/widgets/time.cc src/widgets/progress.cc src/widgets/reading.cc src/widgets/notes.cc src/widgets/library.cc src/widgets/buttons.cc src/widgets/decor.cc src/books.cc src/actions.cc src/editor/session.cc src/editor/sheet_add.cc src/editor/sheet_options.cc src/editor/sheet_page.cc src/editor/sheet_look.cc src/look.cc src/safety.cc src/unlist.cc src/userwidgets.cc src/widgets/script.cc
override CFLAGS   += -Wall -Wextra -Werror -fvisibility=hidden
override CXXFLAGS += -Wall -Wextra -Werror -Wno-missing-field-initializers -fvisibility=hidden -fvisibility-inlines-hidden

override SOURCES += src/qt5/jsengine.cc
override CPPFLAGS += -isystem $(QUICKJS)
override LDFLAGS += $(QUICKJS)/quickjs.o -lrt -lm
ifeq ($(NH_QT_MAJOR),5)
override SOURCES += src/qt5/compat.cc
override CXXFLAGS += -Isrc/qt5 -include src/qt5/compat.h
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
