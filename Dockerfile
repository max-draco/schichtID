# =========================
# Build stage
# =========================
# =========================
# Build stage
# =========================
FROM ubuntu:22.04 AS builder
ARG DEBIAN_FRONTEND=noninteractive
ARG LIBPQXX_VERSION=7.9.2

RUN apt-get update && apt-get install -y \
  build-essential \
  cmake \
  pkg-config \
  git \
  libasio-dev \
  libpq-dev \
  libssl-dev \
  libcurl4-openssl-dev \
  ca-certificates \
  && rm -rf /var/lib/apt/lists/*

# Install libpqxx 7 manually
RUN git clone https://github.com/jtv/libpqxx.git \
 && cd libpqxx \
 && git checkout ${LIBPQXX_VERSION} \
 && cmake -B build -S . -DCMAKE_BUILD_TYPE=Release \
 && cmake --build build -j $(nproc) \
 && cmake --install build

WORKDIR /work
COPY . .

RUN cmake -S . -B build -DCMAKE_BUILD_TYPE=Release \
 && cmake --build build -j $(nproc)

# Copy ALL service binaries you want to run
RUN mkdir -p /out/bin \
 && cp -v /work/build/auth_service /out/bin/ \
 && cp -v /work/build/mail_service /out/bin/ \
 && cp -v /work/build/schichtid /out/bin/

# =========================
# Runtime stage
# =========================
FROM ubuntu:22.04 AS runtime
ARG DEBIAN_FRONTEND=noninteractive

# Install only runtime libs
RUN apt-get update && apt-get install -y \
  libpq5 \
  libpqxx-6.4 \
  libssl3 \
  libcurl4 \
  ca-certificates \
  binutils \
  && rm -rf /var/lib/apt/lists/*

WORKDIR /opt/schichtid
RUN mkdir -p /opt/schichtid/bin

COPY --from=builder /out/bin/ /opt/schichtid/bin/
RUN chmod +x /opt/schichtid/bin/*

CMD ["/opt/schichtid/bin/auth_service"]
