# Assembles the launcher's distributable folder and refuses to finish if
# anything unexpected is in it.
#   cmake -DSRC=<repo> -DLAUNCHER=<exe> -DIMBK=<exe> -DGAME=<exe> -DTRANSLATION=<lang/en, with lang/fr beside it>
#         -DOUT=<dir> -P package_launcher.cmake
# With -DCHECK=<dir> it only checks an existing folder.
#
# The list of files is the real protection. The look at their contents catches
# mix-ups (a game file under an allowed name, original text in a translation);
# it cannot prove where the bytes of a program come from.
cmake_minimum_required(VERSION 3.21)

# Everything the package may contain. The game program and the finished
# translation are built elsewhere, never kept in the repository, and go into
# the download only.
set(ALLOWED
  ImabikisoLauncher.exe
  imbk.exe
  README.txt
  game/ImabikisoPC.exe
  lang/en/story.tsv
  lang/en/menu.tsv
  lang/en/movies.tsv
  lang/en/files/menu_tex1.dds
  lang/en/files/menu_tex3.dds
  lang/en/files/menu_tex4.dds
  lang/en/files/page_icon_tex.dds
  lang/en/files/st.ara
  lang/en/files/st.flw
  lang/fr/ui.tsv
  lang/fr/story.tsv
  lang/fr/menu.tsv
  lang/fr/movies.tsv
  lang/fr/files/menu_tex1.dds
  lang/fr/files/menu_tex3.dds
  lang/fr/files/menu_tex4.dds
  lang/fr/files/page_icon_tex.dds
  lang/fr/files/st.ara
  lang/fr/files/st.flw
  licences/LICENSE.txt
  licences/THIRD_PARTY_NOTICES.md
  licences/DearImGui-LICENSE.txt
  licences/EBGaramond-OFL.txt)
set(ALLOWED_DIRS game lang lang/en lang/en/files lang/fr lang/fr/files licences)
# The finished English and French menu pictures: the only files that may look like the
# game's, each with its exact size.
set(PICTURES)
set(PICTURE_SIZES)
foreach(l en fr)
  list(APPEND PICTURES lang/${l}/files/menu_tex1.dds lang/${l}/files/menu_tex3.dds lang/${l}/files/menu_tex4.dds lang/${l}/files/page_icon_tex.dds)
  list(APPEND PICTURE_SIZES 1048704 1048704 1048704 131200)
endforeach()
set(NAME "Imabikiso Enhanced Edition")
set(ZIP "Imabikiso-Enhanced-Edition.zip")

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
    elseif(NOT f IN_LIST ALLOWED)
      refuse("${f}" "not on the list of files that may be distributed")
    endif()
  endforeach()
endfunction()

function(check_package dir)
  check_names("${dir}")
  foreach(f IN LISTS ALLOWED)
    if(NOT EXISTS "${dir}/${f}")
      refuse("${f}" "missing")
    endif()
    # The name is right; so must be the contents.
    file(SIZE "${dir}/${f}" size)
    set(most 8000000)
    if(f STREQUAL "game/ImabikisoPC.exe")
      set(most 40000000)
    endif()
    if(size GREATER most)
      refuse("${f}" "unexpectedly large (${size} bytes)")
    endif()
    file(READ "${dir}/${f}" head LIMIT 8 HEX)
    # AFS, ELF, SELF ("SCE\0"), PARAM.SFO, CRI containers, PNG, DDS
    list(FIND PICTURES "${f}" picture)
    if(picture GREATER_EQUAL 0)
      list(GET PICTURE_SIZES ${picture} expected)
      if(NOT head MATCHES "^44445320" OR NOT size EQUAL expected)
        refuse("${f}" "is not the expected picture")
      endif()
    elseif(head MATCHES "^(41465300|7f454c46|53434500|00505346|40555446|43524944|89504e47|44445320)")
      refuse("${f}" "has the signature of a game file")
    endif()
    # Folders of the PC it was made on.
    foreach(encoding "UTF-8" "UTF-16LE")
      file(STRINGS "${dir}/${f}" personal ENCODING "${encoding}" REGEX "[Uu]sers[/\\\\]+[A-Za-z]|imbk-(recomp|launcher)|worktrees" LIMIT_COUNT 1)
      if(personal)
        refuse("${f}" "holds a folder name of this PC: ${personal}")
      endif()
    endforeach()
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
foreach(input GAME TRANSLATION)
  if(NOT EXISTS "${${input}}")
    message(FATAL_ERROR "Set IMBK_PACKAGE_${input}: '${${input}}' does not exist")
  endif()
endforeach()
string(RANDOM LENGTH 12 id)
set(STAGE "${OUT}/stage-${id}")
set(DIR "${STAGE}/${NAME}")
file(MAKE_DIRECTORY "${DIR}/licences")
file(COPY_FILE "${LAUNCHER}" "${DIR}/ImabikisoLauncher.exe")
file(COPY_FILE "${IMBK}" "${DIR}/imbk.exe")
# File by file, from the list: whatever else is in those folders stays there.
foreach(f IN LISTS ALLOWED)
  get_filename_component(sub "${f}" DIRECTORY)
  file(MAKE_DIRECTORY "${DIR}/${sub}")
  if(f MATCHES "^lang/([a-z]+)/(.*)$")
    file(COPY_FILE "${TRANSLATION}/../${CMAKE_MATCH_1}/${CMAKE_MATCH_2}" "${DIR}/${f}")
  endif()
endforeach()
file(COPY_FILE "${GAME}" "${DIR}/game/ImabikisoPC.exe")
file(COPY_FILE "${SRC}/LICENSE" "${DIR}/licences/LICENSE.txt")
file(COPY_FILE "${SRC}/THIRD_PARTY_NOTICES.md" "${DIR}/licences/THIRD_PARTY_NOTICES.md")
file(COPY_FILE "${SRC}/launcher/third_party/imgui/LICENSE.txt" "${DIR}/licences/DearImGui-LICENSE.txt")
file(COPY_FILE "${SRC}/launcher/assets/fonts/EBGaramond-OFL.txt" "${DIR}/licences/EBGaramond-OFL.txt")
file(COPY_FILE "${SRC}/launcher/package/README.txt" "${DIR}/README.txt")
check_package("${DIR}")
execute_process(COMMAND "${CMAKE_COMMAND}" -E tar cf "${STAGE}/${ZIP}" --format=zip "${NAME}"
  WORKING_DIRECTORY "${STAGE}" COMMAND_ERROR_IS_FATAL ANY)

# The previous package is replaced only if it is nothing but a package:
# files put there by hand (or a test installation) are reported, not deleted.
if(EXISTS "${OUT}/${NAME}")
  check_names("${OUT}/${NAME}")
  file(REMOVE_RECURSE "${OUT}/${NAME}")
endif()
file(RENAME "${DIR}" "${OUT}/${NAME}")
file(RENAME "${STAGE}/${ZIP}" "${OUT}/${ZIP}")
file(REMOVE_RECURSE "${STAGE}")
message(STATUS "Packaged ${OUT}/${ZIP}")
