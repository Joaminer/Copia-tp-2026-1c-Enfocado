
LIBS=utils commons pthread readline m

SHARED_LIBPATHS=
STATIC_LIBPATHS=../utils

CDEBUG=-g -Wall -DDEBUG -fdiagnostics-color=always
CRELEASE=-O3 -Wall -DNDEBUG

TEST_EXCLUDE=src/main.c
