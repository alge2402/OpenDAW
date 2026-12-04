# Product release and optional, explicitly supplied development identity.
# Project file/protocol versions are intentionally independent.
set(OPENDAW_PRODUCT_VERSION "1.0.0")
set(OPENDAW_DEVELOPMENT_BUILD "" CACHE STRING "Actual development build label; empty when unspecified")
if(NOT OPENDAW_DEVELOPMENT_BUILD MATCHES "^[A-Za-z0-9 ._+()-]*$")
    message(FATAL_ERROR "Development build label contains unsupported characters")
endif()
