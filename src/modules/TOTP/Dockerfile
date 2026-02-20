# ---------- build stage ----------
FROM ubuntu:24.04 AS build
ENV DEBIAN_FRONTEND=noninteractive

RUN apt-get update && apt-get install -y --no-install-recommends \
  build-essential g++ cmake pkg-config git \
  libasio-dev \
  libpqxx-dev libpq-dev \
  libssl-dev \
  libcurl4-openssl-dev \
  ca-certificates \
  && rm -rf /var/lib/apt/lists/*

WORKDIR /app
COPY . .

RUN g++ -std=c++17 main.cpp -o mfa \
  -Isrc/jwt/jwt/include \
  -lpqxx -lpq -lssl -lcrypto -lcurl -pthread

# ---------- runtime stage ----------
FROM ubuntu:24.04 AS runtime
ENV DEBIAN_FRONTEND=noninteractive

RUN apt-get update && apt-get install -y --no-install-recommends \
  libpqxx-dev libpq5 \
  libssl3 \
  libcurl4 \
  ca-certificates \
  && rm -rf /var/lib/apt/lists/*

WORKDIR /app
COPY --from=build /app/mfa /app/mfa

EXPOSE 18088
CMD ["/app/mfa"]
