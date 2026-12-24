# Assembles the launcher's distributable folder and refuses to finish if
# anything in it could come from the game.
#   cmake -DSRC=<repo> -DLAUNCHER=<exe> -DIMBK=<exe> -DOUT=<dir> -P package_launcher.cmake
# With -DCHECK=<dir> it only checks an existing folder.
cmake_minimum_required(VERSION 3.20)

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

function(refuse file why)
  message(FATAL_ERROR "Package refused: ${file}: ${why}")
endfunction()

function(check_package dir)
  file(GLOB_RECURSE files LIST_DIRECTORIES false RELATIVE "${dir}" "${dir}/*" "${dir}/.*")
  foreach(f IN LISTS files)
    list(FIND ALLOWED "${f}" known)
    if(known EQUAL -1)
      refuse("${f}" "not on the list of files that may be distributed")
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
      # Released translations hold no original text: no hiragana (UTF-8 E3 81 xx).
      file(READ "${dir}/${f}" all HEX)
      string(REGEX REPLACE "(..)" "\\1 " all "${all}")
      if(all MATCHES "e3 81 [89ab]")
        refuse("${f}" "contains Japanese text")
      endif()
    endif()
  endforeach()
  foreach(f IN LISTS ALLOWED)
    if(NOT EXISTS "${dir}/${f}")
      refuse("${f}" "missing")
    endif()
  endforeach()
endfunction()

if(CHECK)
  check_package("${CHECK}")
  message(STATUS "${CHECK} contains only files that may be distributed")
  return()
endif()

set(DIR "${OUT}/ImabikisoPC")
# Files left in the folder by hand (or a test installation) are not deleted
# silently: the check below reports them.
file(MAKE_DIRECTORY "${DIR}/lang/en" "${DIR}/licences" "${DIR}/game")
file(COPY_FILE "${LAUNCHER}" "${DIR}/ImabikisoLauncher.exe")
file(COPY_FILE "${IMBK}" "${DIR}/imbk.exe")
file(COPY_FILE "${SRC}/translations/en/story.tsv" "${DIR}/lang/en/story.tsv")
file(COPY_FILE "${SRC}/translations/en/menu.tsv" "${DIR}/lang/en/menu.tsv")
file(COPY_FILE "${SRC}/LICENSE" "${DIR}/licences/LICENSE.txt")
file(COPY_FILE "${SRC}/THIRD_PARTY_NOTICES.md" "${DIR}/licences/THIRD_PARTY_NOTICES.md")
file(COPY_FILE "${SRC}/launcher/third_party/imgui/LICENSE.txt" "${DIR}/licences/DearImGui-LICENSE.txt")
file(COPY_FILE "${SRC}/launcher/assets/fonts/EBGaramond-OFL.txt" "${DIR}/licences/EBGaramond-OFL.txt")
file(COPY_FILE "${SRC}/launcher/package/README.txt" "${DIR}/README.txt")
file(COPY_FILE "${SRC}/launcher/package/game-README.txt" "${DIR}/game/README.txt")
check_package("${DIR}")

file(REMOVE "${OUT}/ImabikisoPC-launcher.zip")
execute_process(COMMAND "${CMAKE_COMMAND}" -E tar cf "${OUT}/ImabikisoPC-launcher.zip" --format=zip ImabikisoPC
  WORKING_DIRECTORY "${OUT}" COMMAND_ERROR_IS_FATAL ANY)
message(STATUS "Packaged ${DIR}")
message(STATUS "The port itself (game/ImabikisoPC.exe) is not included")
