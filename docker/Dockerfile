# =========================
# Build stage
# =========================
FROM ubuntu:24.04 AS builder

ARG DEBIAN_FRONTEND=noninteractive

RUN apt-get update && apt-get install -y \
  build-essential cmake git pkg-config \
  libpqxx-dev libpq-dev \
  libssl-dev libcrypto++-dev \
  libcurl4-openssl-dev \
  ca-certificates \
  && rm -rf /var/lib/apt/lists/*

WORKDIR /work

# copy whole repo
COPY . .

# Build (expects your root CMakeLists.txt builds all module executables)
RUN cmake -S . -B build -DCMAKE_BUILD_TYPE=Release \
 && cmake --build build -j $(nproc)

# Collect artifacts into a clean output folder
RUN mkdir -p /out/bin \
 && find build -maxdepth 3 -type f -executable \
    \( -name "schichtid-*" -o -name "auth" -o -name "oauth" -o -name "keys" -o -name "identity" -o -name "mail" -o -name "audit" -o -name "totp" \) \
    -exec cp -v {} /out/bin/ \; || true

# If your targets have different names, copy everything executable as fallback:
RUN if [ ! "$(ls -A /out/bin 2>/dev/null)" ]; then \
      echo "No named binaries found; copying all executables from build"; \
      find build -type f -executable -exec cp -v {} /out/bin/ \; ; \
    fi


# =========================
# Runtime stage
# =========================
FROM ubuntu:24.04 AS runtime

ARG DEBIAN_FRONTEND=noninteractive

RUN apt-get update && apt-get install -y \
  libpqxx-7.9 libpq5 \
  libssl3 \
  libcurl4 \
  ca-certificates \
  && rm -rf /var/lib/apt/lists/*

WORKDIR /opt/schichtid

COPY --from=builder /out/bin ./bin

# Default (compose will override command per service)
CMD ["/opt/schichtid/bin/schichtid-auth"]
