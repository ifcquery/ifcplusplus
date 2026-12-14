# Builds the library and the console examples, and installs them in /usr/local: docker build -t ifcplusplus .
FROM ubuntu:24.04

RUN apt-get update && \
    apt-get install -y --no-install-recommends cmake g++ make && \
    rm -rf /var/lib/apt/lists/*

COPY . /ifcplusplus
RUN cmake -S /ifcplusplus -B /build -DCMAKE_BUILD_TYPE=Release && \
    cmake --build /build --parallel 8 && \
    cmake --install /build && \
    rm -rf /build
