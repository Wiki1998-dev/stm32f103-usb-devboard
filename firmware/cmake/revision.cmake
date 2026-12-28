cmake_minimum_required(VERSION 3.20)

# Writes the source revision to a header; the file changes only with the revision.
execute_process(COMMAND git describe --always --dirty=+ --abbrev=8 --exclude=*
  WORKING_DIRECTORY ${SOURCE_DIR} OUTPUT_VARIABLE revision
  OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
if(NOT revision)
  set(revision unknown)
endif()
file(CONFIGURE OUTPUT ${OUTPUT} CONTENT "#define FW_REVISION \"@revision@\"\n" @ONLY)
