# Adapted from Jason Turner's cpp-best-practices/cmake_template
# Target-scoped static analyzer integration so third-party FetchContent dependencies
# are never linted by clang-tidy, cppcheck, or include-what-you-use.

function(selfano_configure_static_analyzers warnings_as_errors)
  if(SELFANO_ENABLE_CLANG_TIDY)
    find_program(SELFANO_CLANG_TIDY_EXE NAMES clang-tidy)
    if(SELFANO_CLANG_TIDY_EXE)
      set(_tidy_cmd
          ${SELFANO_CLANG_TIDY_EXE}
          -extra-arg=-Wno-unknown-warning-option
          -extra-arg=-Wno-ignored-optimization-argument
          -extra-arg=-Wno-unused-command-line-argument
      )
      if(warnings_as_errors)
        list(APPEND _tidy_cmd -warnings-as-errors=*)
      endif()
      set(SELFANO_CLANG_TIDY_COMMAND "${_tidy_cmd}" CACHE INTERNAL "clang-tidy command")
      message(STATUS "Static analysis: clang-tidy enabled (${SELFANO_CLANG_TIDY_EXE})")
    else()
      message(WARNING "SELFANO_ENABLE_CLANG_TIDY=ON but clang-tidy was not found in PATH")
    endif()
  else()
    set(SELFANO_CLANG_TIDY_COMMAND "" CACHE INTERNAL "clang-tidy command")
  endif()

  if(SELFANO_ENABLE_CPPCHECK)
    find_program(SELFANO_CPPCHECK_EXE NAMES cppcheck)
    if(SELFANO_CPPCHECK_EXE)
      if(CMAKE_GENERATOR MATCHES ".*Visual Studio.*")
        set(_cppcheck_template "vs")
      else()
        set(_cppcheck_template "gcc")
      endif()

      set(_cppcheck_cmd
          ${SELFANO_CPPCHECK_EXE}
          --template=${_cppcheck_template}
          --enable=style,performance,warning,portability
          --inline-suppr
          --inconclusive
          --suppress=cppcheckError
          --suppress=internalAstError
          --suppress=unmatchedSuppression
          --suppress=passedByValue
          --suppress=syntaxError
          --suppress=preprocessorErrorDirective
          --suppress=knownConditionTrueFalse
          --suppress=missingIncludeSystem
          --suppress=*:${CMAKE_BINARY_DIR}/_deps/*
          --suppress=*:${CMAKE_SOURCE_DIR}/.fetchcontent/*
      )
      if(CMAKE_CXX_STANDARD)
        list(APPEND _cppcheck_cmd --std=c++${CMAKE_CXX_STANDARD})
      endif()
      if(warnings_as_errors)
        list(APPEND _cppcheck_cmd --error-exitcode=2)
      endif()
      set(SELFANO_CPPCHECK_COMMAND "${_cppcheck_cmd}" CACHE INTERNAL "cppcheck command")
      message(STATUS "Static analysis: cppcheck enabled (${SELFANO_CPPCHECK_EXE})")
    else()
      message(WARNING "SELFANO_ENABLE_CPPCHECK=ON but cppcheck was not found in PATH")
    endif()
  else()
    set(SELFANO_CPPCHECK_COMMAND "" CACHE INTERNAL "cppcheck command")
  endif()

  if(SELFANO_ENABLE_IWYU)
    find_program(SELFANO_IWYU_EXE NAMES include-what-you-use iwyu)
    if(SELFANO_IWYU_EXE)
      set(SELFANO_IWYU_COMMAND "${SELFANO_IWYU_EXE}" CACHE INTERNAL "include-what-you-use command")
      message(STATUS "Static analysis: include-what-you-use enabled (${SELFANO_IWYU_EXE})")
    else()
      message(WARNING "SELFANO_ENABLE_IWYU=ON but include-what-you-use was not found in PATH")
    endif()
  else()
    set(SELFANO_IWYU_COMMAND "" CACHE INTERNAL "include-what-you-use command")
  endif()
endfunction()

function(selfano_enable_static_analyzers target_name)
  if(SELFANO_CLANG_TIDY_COMMAND)
    set_target_properties(${target_name} PROPERTIES CXX_CLANG_TIDY "${SELFANO_CLANG_TIDY_COMMAND}")
  endif()
  if(SELFANO_CPPCHECK_COMMAND)
    set_target_properties(${target_name} PROPERTIES CXX_CPPCHECK "${SELFANO_CPPCHECK_COMMAND}")
  endif()
  if(SELFANO_IWYU_COMMAND)
    set_target_properties(${target_name} PROPERTIES
      CXX_INCLUDE_WHAT_YOU_USE "${SELFANO_IWYU_COMMAND}"
    )
  endif()
endfunction()
