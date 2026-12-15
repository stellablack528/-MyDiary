FROM debian:trixie-slim AS build
ARG CMAKE_BUILD_PARALLEL_LEVEL=4
WORKDIR /src
COPY scripts/setup-drogon.sh scripts/
RUN bash scripts/setup-drogon.sh --install-deps --root /opt/drogon \
    && rm -rf /opt/drogon/source /var/lib/apt/lists/*
COPY server/CMakeLists.txt server/config.json server/schema.sql server/anonymous-words.txt server/
COPY server/src/ server/src/
COPY shared/ shared/
RUN cmake -S server -B /build -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_PREFIX_PATH=/opt/drogon/install \
    && cmake --build /build --parallel "${CMAKE_BUILD_PARALLEL_LEVEL}"

FROM debian:trixie-slim AS runtime
RUN apt-get update \
    && apt-get install -y --no-install-recommends \
       ca-certificates curl libjsoncpp26 libsqlite3-0 libssl3t64 libstdc++6 libuuid1 zlib1g \
    && rm -rf /var/lib/apt/lists/* \
    && groupadd --gid 10001 soulharbor \
    && useradd --no-create-home --uid 10001 --gid soulharbor --shell /usr/sbin/nologin soulharbor \
    && install -d -m 0700 -o soulharbor -g soulharbor /opt/soulharbor/data
WORKDIR /opt/soulharbor
COPY --from=build /build/soulharbor-server /build/config.json /build/schema.sql /build/anonymous-words.txt ./
USER soulharbor
EXPOSE 8080
ENTRYPOINT ["./soulharbor-server", "config.json"]
