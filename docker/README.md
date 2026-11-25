# Alice server

A Docker container for a home server: the game, and a small website that is both its panel and the way in. Whoever has the Alice
client and the game password can join; mods, scenario and newer versions of Alice come from the server. Everybody owns
Victoria II; its files are never sent.

Needs a 64-bit Intel/AMD machine with AVX2, about 1 GB of free memory, Docker, and a Cloudflare tunnel (any tunnel that ends in
https will do). No port of the router is opened.

## Passwords
- `PASSWORD` (up to 16 characters): download, see the game, join.
- `OWNER_PASSWORD` (at least 12 characters): also switch scenario, load, save, kick, upload. Keep it to yourself.
- On the home network the website opens as owner without a password when it is opened by its number
  (`http://192.168.x.x:18085`). `LAN_ADMIN=off` turns that off.

Twelve wrong passwords from one address lock that address out for ten minutes.

## Install
CasaOS: build the image on the server (`DOCKER_BUILDKIT=1 docker compose build`, then `docker tag alice-engine-server alice-engine-server:local`),
fill in the two passwords in `casaos-compose.yml`, and `casaos-cli app-management install -f casaos-compose.yml`.
Plain Docker: copy `.env.example` to `.env`, fill it in, `mkdir -p data && sudo chown -R 1000:1000 data`,
`docker compose up -d --build`.

In the tunnel, add a hostname that points to `http://<server>:18085`.

## Uploading mods and scenarios (your Windows PC)
Make the scenario in the launcher as usual, then in this folder:

    .\publish.ps1 https://your.domain

It asks for the owner password, uploads Alice, the newest scenario and its mods (only what is different), and plays it.

## Friends
Open the website, enter the game password, *Download Alice*, unpack it into their Victoria II folder, start `launch_alice_engine.exe`.
The first time, *Make scenario* is needed once to get to the main menu. Then *Multi Player*, the domain, the game password, *Join
server*. Before a new version of Alice is installed they are asked; replaced files are kept in `alice-backup`.

## Playing
Anybody can start the game, pause, and change the speed. It waits for the slowest player. If someone drops out it pauses; they
get their country back when they join again. A player who goes out of sync is repaired. When everybody has left, it pauses and
saves. After a restart it continues from the newest save of the scenario.

Inside the home one can also join by the server's number and the password directly, if one has the same Alice, scenario and mod.
