# This file is part of Telegram Desktop,
# the official desktop application for the Telegram messaging service.
#
# For license and copyright information please follow this link:
# https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL

# FakeVim: the Vim emulation from Qt Creator, standalone build by hluk.
# It drives the message field in SourceFiles/chat_helpers/vim_mode.cpp.

add_library(lib_fakevim STATIC)
init_target(lib_fakevim "(external)")

add_library(tdesktop::lib_fakevim ALIAS lib_fakevim)

set(fakevim_loc ${third_party_loc}/fakevim/fakevim)
set(fakevim_gen ${CMAKE_CURRENT_BINARY_DIR}/fakevim_gen)

# Upstream generates this header with GenerateExportHeader; a static library
# exports nothing.
file(CONFIGURE OUTPUT ${fakevim_gen}/private/fakevim_export.h
    CONTENT "#pragma once\n#define FAKEVIM_EXPORT\n" @ONLY)

nice_target_sources(lib_fakevim ${fakevim_loc}
PRIVATE
    fakevimactions.cpp
    fakevimactions.h
    fakevimhandler.cpp
    fakevimhandler.h
)

set_target_properties(lib_fakevim PROPERTIES AUTOMOC ON)

target_include_directories(lib_fakevim
PUBLIC
    ${fakevim_loc}
    ${fakevim_gen}
)

target_compile_definitions(lib_fakevim
PUBLIC
    FAKEVIM_STANDALONE
PRIVATE
    UTILS_STATIC_LIBRARY
)

# common_options sets QT_NO_KEYWORDS, which drops the forever macro upstream uses.
file(CONFIGURE OUTPUT ${fakevim_gen}/fakevim_keywords.h
    CONTENT "#pragma once\n#define forever for (;;)\n" @ONLY)
target_compile_options(lib_fakevim PRIVATE -include ${fakevim_gen}/fakevim_keywords.h)

target_link_libraries(lib_fakevim
PUBLIC
    desktop-app::external_qt
)

if (NOT MSVC)
    target_compile_options(lib_fakevim PRIVATE -w)
endif()
