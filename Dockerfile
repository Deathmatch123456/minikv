FROM ubuntu:24.04 AS build

RUN apt-get update \
    && apt-get install -y --no-install-recommends ca-certificates cmake g++ \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /src
COPY . .
RUN cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF \
    && cmake --build build --target minikv-server --parallel 2

FROM ubuntu:24.04
COPY --from=build /src/build/minikv-server /usr/local/bin/minikv-server
WORKDIR /data
VOLUME ["/data"]
EXPOSE 6379
ENTRYPOINT ["/usr/local/bin/minikv-server", "--host", "0.0.0.0", "--aof", "/data/minikv.aof"]
