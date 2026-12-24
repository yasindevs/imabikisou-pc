# Assembles the launcher's distributable folder and refuses to finish if
# anything unexpected is in it.
#   cmake -DSRC=<repo> -DLAUNCHER=<exe> -DIMBK=<exe> -DOUT=<dir> -P package_launcher.cmake
# With -DCHECK=<dir> it only checks an existing folder.
#
# The list of files is the real protection. The look at their contents catches
# mix-ups (a game file under an allowed name, original text in a translation);
# it cannot prove where the bytes of a program come from.
cmake_minimum_required(VERSION 3.21)

# Everything the package may contain. The port (game/ImabikisoPC.exe and its
# DLLs) is built separately and is not packaged here: it holds code translated
# from the game's program.
set(ALLOWED
  ImabikisoLauncher.exe
  imbk.exe
  README.txt
  game/README.txt
  lang/en/story.tsv
  lang/en/menu.tsv
  licences/LICENSE.txt
  licences/THIRD_PARTY_NOTICES.md
  licences/DearImGui-LICENSE.txt
  licences/EBGaramond-OFL.txt)
# May also be there; the game works without them.
set(OPTIONAL lang/en/movies.tsv)
set(ALLOWED_DIRS game lang lang/en licences)

function(refuse file why)
  message(FATAL_ERROR "Package refused: ${file}: ${why}")
endfunction()

# Only known names, and no link to somewhere else.
function(check_names dir)
  if(IS_SYMLINK "${dir}")
    refuse("${dir}" "is a link")
  endif()
  file(GLOB_RECURSE entries LIST_DIRECTORIES true RELATIVE "${dir}" "${dir}/*" "${dir}/.*")
  foreach(f IN LISTS entries)
    if(IS_SYMLINK "${dir}/${f}")
      refuse("${f}" "is a link")
    elseif(IS_DIRECTORY "${dir}/${f}")
      if(NOT f IN_LIST ALLOWED_DIRS)
        refuse("${f}" "not on the list of folders that may be distributed")
      endif()
    elseif(NOT f IN_LIST ALLOWED AND NOT f IN_LIST OPTIONAL)
      refuse("${f}" "not on the list of files that may be distributed")
    endif()
  endforeach()
endfunction()

function(check_package dir)
  check_names("${dir}")
  foreach(f IN LISTS ALLOWED OPTIONAL)
    if(NOT EXISTS "${dir}/${f}")
      if(f IN_LIST OPTIONAL)
        continue()
      endif()
      refuse("${f}" "missing")
    endif()
    # The name is right; so must be the contents.
    file(SIZE "${dir}/${f}" size)
    if(size GREATER 8000000)
      refuse("${f}" "unexpectedly large (${size} bytes)")
    endif()
    file(READ "${dir}/${f}" head LIMIT 8 HEX)
    # AFS, ELF, SELF ("SCE\0"), PARAM.SFO, CRI containers, PNG, DDS
    if(head MATCHES "^(41465300|7f454c46|53434500|00505346|40555446|43524944|89504e47|44445320)")
      refuse("${f}" "has the signature of a game file")
    endif()
    if(f MATCHES "\\.exe$")
      if(NOT head MATCHES "^4d5a")
        refuse("${f}" "is not a Windows program")
      endif()
    elseif(f MATCHES "\\.tsv$")
      # Released translations hold no original text. Beyond ASCII only accented
      # Latin letters and typographic marks (dashes, quotes) are expected, in
      # UTF-8; Japanese, in any encoding, leaves other bytes behind.
      file(READ "${dir}/${f}" all HEX)
      string(REGEX REPLACE "(..)" "\\1 " all "${all}")
      string(REGEX REPLACE "(c[2-5] [89ab]. |e2 [89]. [89ab]. )" "" all "${all}")
      if(all MATCHES "(^| )[89a-f][0-9a-f] ")
        refuse("${f}" "contains Japanese text or is not UTF-8")
      endif()
    endif()
  endforeach()
endfunction()

if(CHECK)
  check_package("${CHECK}")
  message(STATUS "${CHECK} contains only files that may be distributed")
  return()
endif()

# Assembled in a new folder, checked there, and only then put in place.
string(RANDOM LENGTH 12 id)
set(STAGE "${OUT}/stage-${id}")
set(DIR "${STAGE}/ImabikisoPC")
file(MAKE_DIRECTORY "${DIR}/lang/en" "${DIR}/licences" "${DIR}/game")
file(COPY_FILE "${LAUNCHER}" "${DIR}/ImabikisoLauncher.exe")
file(COPY_FILE "${IMBK}" "${DIR}/imbk.exe")
file(COPY_FILE "${SRC}/translations/en/story.tsv" "${DIR}/lang/en/story.tsv")
file(COPY_FILE "${SRC}/translations/en/menu.tsv" "${DIR}/lang/en/menu.tsv")
if(EXISTS "${SRC}/translations/en/movies.tsv")
  file(COPY_FILE "${SRC}/translations/en/movies.tsv" "${DIR}/lang/en/movies.tsv")
else()
  message(STATUS "No translations/en/movies.tsv: packaged without video subtitles")
endif()
file(COPY_FILE "${SRC}/LICENSE" "${DIR}/licences/LICENSE.txt")
file(COPY_FILE "${SRC}/THIRD_PARTY_NOTICES.md" "${DIR}/licences/THIRD_PARTY_NOTICES.md")
file(COPY_FILE "${SRC}/launcher/third_party/imgui/LICENSE.txt" "${DIR}/licences/DearImGui-LICENSE.txt")
file(COPY_FILE "${SRC}/launcher/assets/fonts/EBGaramond-OFL.txt" "${DIR}/licences/EBGaramond-OFL.txt")
file(COPY_FILE "${SRC}/launcher/package/README.txt" "${DIR}/README.txt")
file(COPY_FILE "${SRC}/launcher/package/game-README.txt" "${DIR}/game/README.txt")
check_package("${DIR}")
execute_process(COMMAND "${CMAKE_COMMAND}" -E tar cf "${STAGE}/ImabikisoPC-launcher.zip" --format=zip ImabikisoPC
  WORKING_DIRECTORY "${STAGE}" COMMAND_ERROR_IS_FATAL ANY)

# The previous package is replaced only if it is nothing but a package:
# files put there by hand (or a test installation) are reported, not deleted.
if(EXISTS "${OUT}/ImabikisoPC")
  check_names("${OUT}/ImabikisoPC")
  file(REMOVE_RECURSE "${OUT}/ImabikisoPC")
endif()
file(RENAME "${DIR}" "${OUT}/ImabikisoPC")
file(RENAME "${STAGE}/ImabikisoPC-launcher.zip" "${OUT}/ImabikisoPC-launcher.zip")
file(REMOVE_RECURSE "${STAGE}")
message(STATUS "Packaged ${OUT}/ImabikisoPC")
message(STATUS "The port itself (game/ImabikisoPC.exe) is not included")
