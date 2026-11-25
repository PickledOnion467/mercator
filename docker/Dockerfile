FROM rust:1-slim-trixie AS build
WORKDIR /src
COPY online /src
RUN apt-get update && apt-get install -y --no-install-recommends gcc libc6-dev make \
 && cargo build --release --locked -p alice-gateway

# Project Alice dedicated server.
# Runs the very same AliceEngine.exe as the players (under Wine), because multiplayer only stays in sync when everybody
# calculates with identical code. The server draws nothing: it needs no Victoria II files, fonts or graphics.
FROM debian:trixie-slim

RUN apt-get update \
 && apt-get install -y --no-install-recommends wine wine64 ca-certificates tini \
 && rm -rf /var/lib/apt/lists/* \
 && useradd --uid 1000 --create-home alice \
 && mkdir /data && chown alice:alice /data

USER alice
ENV WINEPREFIX=/home/alice/.wine WINEDEBUG=-all WINEDLLOVERRIDES="mscoree,mshtml="
RUN wineboot --init && wineserver --wait

WORKDIR /home/alice
COPY --from=build /src/target/release/alice-gateway /usr/local/bin/
COPY --chmod=755 entrypoint.sh alice-ctl /usr/local/bin/

VOLUME /data
EXPOSE 19840/tcp 8080/tcp
ENTRYPOINT ["tini", "--", "entrypoint.sh"]
