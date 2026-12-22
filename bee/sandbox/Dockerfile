# The sandbox of this project's bees: gcc and the C library's headers, with the sanitizers gcc brings (libasan,
# libubsan). No network at run time. The base is pinned by its digest, the same as the hive's judge image
# (tools/judge/Dockerfile.base of Bee-ruche/hive).
FROM mirror.gcr.io/library/ubuntu@sha256:24737cef17f4e22b1977df7d9a05e77c4e28b7da5b8911f8d8ccda136bf3573c
RUN apt-get -o Acquire::Retries=5 update -q \
 && DEBIAN_FRONTEND=noninteractive apt-get -o Acquire::Retries=5 install -y -q --no-install-recommends gcc libc6-dev \
 && rm -rf /var/lib/apt/lists/*
USER 65534:65534
WORKDIR /work
