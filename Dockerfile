FROM debian:bookworm-slim
RUN apt-get update && apt-get install -y --no-install-recommends build-essential gcc-arm-linux-gnueabi bc lzop u-boot-tools libssl-dev file && rm -rf /var/lib/apt/lists/*
WORKDIR /build
