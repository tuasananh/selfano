# Adapted from Jason Turner's cpp-best-practices/cmake_template
# Reference: https://github.com/cpp-best-practices/cppbestpractices/blob/master/02-Use_the_Tools_Available.md

function(selfano_set_project_warnings target_name warnings_as_errors)
  set(MSVC_WARNINGS
      /W4          # Baseline high warning level
      /utf-8       # Treat source and execution charsets as UTF-8
      /permissive- # Standards conformance mode for MSVC
      /w14263      # Member function does not override any base class virtual member function
      /w14265      # Class has virtual functions, but destructor is not virtual
      /we4289      # Nonstandard extension: for-loop control variable used outside loop scope
      /w14545      # Expression before comma evaluates to a function missing an argument list
      /w14546      # Function call before comma missing argument list
      /w14547      # Operator before comma has no effect
      /w14549      # Operator before comma has no effect; did you intend another operator?
      /w14555      # Expression has no effect
      /w14905      # Wide string literal cast to LPSTR
      /w14906      # String literal cast to LPWSTR
      /w14928      # Illegal copy-initialization; more than one user-defined conversion applied
  )

  set(CLANG_WARNINGS
      -Wall
      -Wextra               # Reasonable and standard
      -Wshadow              # Warn if a variable declaration shadows one from a parent context
      -Wnon-virtual-dtor    # Warn if a class with virtual functions has a non-virtual destructor
      -Wold-style-cast      # Warn for C-style casts
      -Wcast-align          # Warn for potential performance problem casts
      -Wunused              # Warn on anything being unused
      -Woverloaded-virtual  # Warn if you overload (not override) a virtual function
      -Wpedantic            # Warn if non-standard C++ is used
      -Wconversion          # Warn on type conversions that may lose data
      -Wsign-conversion     # Warn on sign conversions
      -Wnull-dereference    # Warn if a null dereference is detected
      -Wdouble-promotion    # Warn if float is implicitly promoted to double
      -Wformat=2            # Warn on security issues around printf-style format functions
      -Wimplicit-fallthrough # Warn on switch fallthrough without [[fallthrough]]
  )

  # Note: -Wuseless-cast is intentionally omitted because cross-platform casts
  # (e.g. static_cast<std::size_t> / static_cast<std::uint64_t>) are required on
  # Windows and wasm32 even when identical on Linux x86_64.
  set(GCC_WARNINGS
      ${CLANG_WARNINGS}
      -Wmisleading-indentation # Warn if indentation implies blocks where blocks do not exist
      -Wduplicated-cond        # Warn if if / else chain has duplicated conditions
      -Wduplicated-branches    # Warn if if / else branches have duplicated code
      -Wlogical-op             # Warn about logical ops used where bitwise ops were likely meant
      -Wsuggest-override       # Warn if an overridden member function lacks 'override' or 'final'
  )

  if(warnings_as_errors)
    list(APPEND MSVC_WARNINGS /WX)
    list(APPEND CLANG_WARNINGS -Werror)
    list(APPEND GCC_WARNINGS -Werror)
  endif()

  if(MSVC)
    set(PROJECT_WARNINGS_CXX ${MSVC_WARNINGS})
  elseif(CMAKE_CXX_COMPILER_ID MATCHES ".*Clang")
    set(PROJECT_WARNINGS_CXX ${CLANG_WARNINGS})
  elseif(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    set(PROJECT_WARNINGS_CXX ${GCC_WARNINGS})
  else()
    message(AUTHOR_WARNING "No compiler warnings set for CXX compiler: '${CMAKE_CXX_COMPILER_ID}'")
    set(PROJECT_WARNINGS_CXX "")
  endif()

  target_compile_options(${target_name} INTERFACE
    $<$<COMPILE_LANGUAGE:CXX>:${PROJECT_WARNINGS_CXX}>
  )
endfunction()
