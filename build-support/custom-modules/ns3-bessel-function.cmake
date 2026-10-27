# Copyright (c) 2024 University of Padova
#
# SPDX-License-Identifier: GPL-2.0-only
#
# Author: Matteo Pagin <mattpagg@gmail.com>

# Check for an implementation of the Bessel functions, required by
# CircularApertureAntennaModel, and set HAVE_BESSEL_FUNC. Every module that
# depends on it must call this macro instead of using the result of another
# module, as the order in which the modules are processed depends on the enabled
# ones. Clang libc++ (e.g., on macOS) does not provide the C++17 special
# functions, which are then taken from Boost.
macro(check_bessel_function)
  check_cxx_source_compiles(
    "#include <cmath>
    int main()
    {
      return std::cyl_bessel_j(1, 1);
    }"
    HAVE_STD_BESSEL_FUNC
  )
  if(NOT HAVE_STD_BESSEL_FUNC)
    check_include_files(
      "boost/math/special_functions/bessel.hpp" HAVE_BOOST_BESSEL_FUNC LANGUAGE
      CXX
    )
  endif()

  set(HAVE_BESSEL_FUNC OFF)
  if(HAVE_STD_BESSEL_FUNC OR HAVE_BOOST_BESSEL_FUNC)
    set(HAVE_BESSEL_FUNC ON)
  endif()
endmacro()
