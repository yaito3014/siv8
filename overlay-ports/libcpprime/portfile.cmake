vcpkg_from_github(
    OUT_SOURCE_PATH SOURCE_PATH
    REPO sortA0329/libcpprime
    REF 640065c24d7872c38c22e450009546de088c6492
    SHA512 24feb402893ea8d1105d27475048e8ca6c38e7fc46f6a1a29480714324d2276682f8cc8ad5978e7638594ba455c98e92ec2018cd74963189dd1722c8f9a95052
    HEAD_REF main
)

file(COPY "${CMAKE_CURRENT_LIST_DIR}/CMakeLists.txt" DESTINATION "${SOURCE_PATH}")

vcpkg_cmake_configure(SOURCE_PATH "${SOURCE_PATH}")
vcpkg_cmake_install()
vcpkg_cmake_config_fixup(PACKAGE_NAME unofficial-libcpprime CONFIG_PATH share/unofficial-libcpprime)

set(VCPKG_POLICY_EMPTY_PACKAGE enabled)

vcpkg_install_copyright(FILE_LIST "${SOURCE_PATH}/LICENSE")
