# Two stages: "sync" fetches the source with native tools, "build" has the
# Intel tools of Android 8.1.
FROM ubuntu:22.04 AS sync
RUN apt-get update && apt-get install -y --no-install-recommends ca-certificates curl git git-lfs gnupg python3 openssh-client rsync && rm -rf /var/lib/apt/lists/*
RUN curl -fsSL https://storage.googleapis.com/git-repo-downloads/repo -o /usr/local/bin/repo && chmod 755 /usr/local/bin/repo
WORKDIR /a

FROM --platform=linux/amd64 ubuntu:18.04 AS build
RUN dpkg --add-architecture i386 && apt-get update && apt-get install -y --no-install-recommends \
  bc bison build-essential ca-certificates ccache curl flex g++-multilib gcc-multilib git gnupg gperf imagemagick \
  lib32ncurses5-dev lib32readline-dev lib32z1-dev liblz4-tool libncurses5 libncurses5-dev libsdl1.2-dev libssl-dev \
  libxml2 libxml2-utils lzop openjdk-8-jdk-headless pngcrush python python-mako rsync schedtool squashfs-tools unzip xsltproc zip zlib1g-dev \
  && rm -rf /var/lib/apt/lists/*
# Jack and old downloads want TLS 1.0, which newer Java 8 refuses.
RUN sed -i 's/TLSv1, TLSv1.1, //' /etc/java-8-openjdk/security/java.security
ENV LC_ALL=C USER=build HOME=/a/home
WORKDIR /a
