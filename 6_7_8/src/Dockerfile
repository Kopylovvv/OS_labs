FROM ubuntu:24.04
RUN apt-get update && apt-get install -y --no-install-recommends \
    g++ cmake make libzmq3-dev python3 strace procps \
    && rm -rf /var/lib/apt/lists/*
WORKDIR /lab
COPY . /lab/src
RUN cmake -S src -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j 2
CMD ["./build/controller"]
