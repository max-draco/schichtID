cmake_minimum_required(VERSION 3.16)
project(schichtId LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

add_compile_options(-Wall -Wextra -Wno-unused-parameter)

# ---- Dependencies ----
find_package(OpenSSL REQUIRED)
find_package(Threads REQUIRED)
find_package(PkgConfig REQUIRED)
find_package(CURL REQUIRED)          # ✅ REQUIRED for CURL::libcurl
pkg_check_modules(PQXX REQUIRED libpqxx)
pkg_check_modules(PQ REQUIRED libpq)

include_directories(
  ${PQXX_INCLUDE_DIRS}
  ${CMAKE_SOURCE_DIR}/src/includes
  ${CMAKE_SOURCE_DIR}/src/includes/jwt/jwt/include
)

link_directories(${PQXX_LIBRARY_DIRS})

# =========================
# CLI (schichtid)
# =========================
add_executable(schichtid
  src/cli/cli.cpp
)

target_link_libraries(schichtid
 ${PQXX_LIBRARIES}
  ${PQ_LIBRARIES}
  OpenSSL::SSL OpenSSL::Crypto
  Threads::Threads
  CURL::libcurl
)

# =========================
# Auth service
# =========================
add_executable(auth_service
  src/modules/Auth/main.cpp
  src/includes/wsDbConfig/db.cpp
)

target_link_libraries(auth_service
 ${PQXX_LIBRARIES}
  ${PQ_LIBRARIES}
  OpenSSL::SSL OpenSSL::Crypto
  Threads::Threads
  CURL::libcurl
)

target_compile_definitions(auth_service PRIVATE SERVICE_NAME="auth_service")

# =========================
# Mail service
# =========================
add_executable(mail_service
  src/modules/mail/main.cpp
  src/modules/mail/smtp_sender.cpp
  src/includes/wsDbConfig/db.cpp
)

target_link_libraries(mail_service
 ${PQXX_LIBRARIES}
  ${PQ_LIBRARIES}
  OpenSSL::SSL OpenSSL::Crypto
  Threads::Threads
  CURL::libcurl
)

target_compile_definitions(mail_service PRIVATE SERVICE_NAME="mail_service")

# =========================
# Identity service
# =========================
add_executable(identity_service
  src/modules/identity/main.cpp
  src/includes/wsDbConfig/db.cpp
)

target_link_libraries(identity_service
 ${PQXX_LIBRARIES}
  ${PQ_LIBRARIES}
  OpenSSL::SSL OpenSSL::Crypto
  Threads::Threads
  CURL::libcurl
)

target_compile_definitions(identity_service PRIVATE SERVICE_NAME="identity_service")

# =========================
# TOTP service
# =========================
add_executable(totp_service
  src/modules/TOTP/main.cpp
  src/includes/wsDbConfig/db.cpp
)

target_link_libraries(totp_service
 ${PQXX_LIBRARIES}
  ${PQ_LIBRARIES}
  OpenSSL::SSL OpenSSL::Crypto
  Threads::Threads
  CURL::libcurl
)

target_compile_definitions(totp_service PRIVATE SERVICE_NAME="totp_service")

# =========================
# Keys service
# =========================
add_executable(keys_service
  src/modules/keys/main.cpp
  src/includes/wsDbConfig/db.cpp
)

target_link_libraries(keys_service
 ${PQXX_LIBRARIES}
  ${PQ_LIBRARIES}
  OpenSSL::SSL OpenSSL::Crypto
  Threads::Threads
  CURL::libcurl
)

target_compile_definitions(keys_service PRIVATE SERVICE_NAME="keys_service")

# =========================
# OAuth service
# =========================
add_executable(oauth_service
  src/modules/oauth/main.cpp
  src/includes/wsDbConfig/db.cpp
)

target_link_libraries(oauth_service
   ${PQXX_LIBRARIES}
  ${PQ_LIBRARIES}
  OpenSSL::SSL OpenSSL::Crypto
  Threads::Threads
  CURL::libcurl
)

target_compile_definitions(oauth_service PRIVATE SERVICE_NAME="oauth_service")

# =========================
# Audit service
# =========================
add_executable(audit_service
  src/modules/audit/main.cpp
  src/includes/wsDbConfig/db.cpp
)

target_link_libraries(audit_service
 ${PQXX_LIBRARIES}
  ${PQ_LIBRARIES}
  OpenSSL::SSL OpenSSL::Crypto
  Threads::Threads
  CURL::libcurl
)

target_compile_definitions(audit_service PRIVATE SERVICE_NAME="audit_service")

# =========================
# Login service (hosted UI + social OAuth)
# =========================
add_executable(login_service
  src/modules/login/main.cpp
)

target_link_libraries(login_service
  OpenSSL::SSL OpenSSL::Crypto
  Threads::Threads
  CURL::libcurl
)

target_compile_definitions(login_service PRIVATE SERVICE_NAME="login_service")
