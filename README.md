# Phone In The Box! 

In my never ending effort to reduce my phone time, this is my take on making a tracking device where I can attempt to get a high score of putting my phone in the box.
While there are many screen time limiting apps and I have used a bunch, I find my main issue is if my phone is in the pocket, my lizard brain is going to go for it. 
Yeah yeah, self control is hard, I'm not above admitting that I have a control issue, but after testing out making a space for my phone I realized it worked really well.
So the goal of this is to make it's own space, and start tracking how long I leave it in that space, as I'm a sucker for competition and bettering my own score. 

A few design decision/notes on why I did what I did:
* I chose to use an NFC tag (largely after learning device NFC tags rotate and this would require an android app, and I hate kotlin), but it also benefits my purpose. This allows my tracker to not depend on my phone being on, which I consider a feature and not a bug.
* I forgo having a screen, but using a self hosted webpage so I can query the stats from there, and not deal with a screen. (I still need to add an LED status to know that the device has been seated properly, that's a bit finicky at times).
* I had to turn off my NFC while using it, which is easy enough to do in settings, otherwise the two tags conflict, so that is something you will need to do.
* I keep mine physically plugged in, as it makes the box immobile, which is the goal. A mobile box defeats the point, then I'm just carrying my phone around in a heavy case. 

## Requirements

### Hardware
- Raspberry Pi 3 B+
- NXP OM27160B1HN evaluation kit (PN7160 NFC controller, SPI version)
- NTAG213 NFC sticker, attached to the phone

### Software
- Ubuntu 20.04 (64-bit) on the Raspberry Pi
- C++17, built with Bazel 9
- Python 3.8 with Flask
- JavaScript with Chart.js
- SQLite

### Reference documents
- NXP AN12991: evaluation kit quick start, including how to attach it to the Pi
- NXP UM11495: PN7160 user manual
- NXP PN7160 datasheet
- NFC Forum NCI 2.0 specification

## Project Design Overview

### System
```mermaid
flowchart LR
  subgraph phone["Phone"]
    tag["NFC tag"]
  end
  nfc["PN7160<br/>NFC reader"]
  subgraph pi["Raspberry Pi"]
    app["C++ NFC app"]
    db[("SQLite")]
    web["Flask web server"]
  end
  page["Web page<br/>JavaScript + Chart.js"]
  led(("Status LED<br/>(planned)"))

  tag -. "NFC" .- nfc
  nfc <-- "SPI" --> app
  nfc -- "IRQ" --> app
  app -- "VEN" --> nfc
  app -- "time per tag, every minute" --> db
  db -- "stats per tag" --> web
  app -- "active tag ID (socket)" --> web
  web <-- "web API" --> page
  app -.-> led
```

- **C++ app:** talks to the PN7160 over SPI and times how long each tag stays on
  the reader. It saves each tag's daily total to SQLite once a minute, and again
  when the tag leaves.
- **Flask web server:** reads the saved totals from SQLite, and asks the C++ app
  over a local socket which tag is on the reader now.
- **Web page:** shows the active tag and a chart of minutes per day. It's meant
  for the local network only and has no login.

![The web page: the tag on the reader now and a bar chart of minutes per day](docs/images/web_page.png)

Days start at midnight US Eastern time, configurable in the `app/config.h`.

### NFC states
```mermaid
stateDiagram-v2
  [*] --> Off
  Off --> Init: VEN on
  Init --> Idle: CORE_RESET_CMD, then CORE_INIT_CMD
  Idle --> Discovery: RF_DISCOVER_CMD (NFC-A only)
  Discovery --> TagActive: RF_INTF_ACTIVATED_NTF
  TagActive --> TagActive: presence check every 200 ms
  TagActive --> Discovery: tag gone, RF_DEACTIVATE_CMD
  Discovery --> Idle: unsupported card, RF_DEACTIVATE_CMD
```
The chip always runs at full power, as I had lots of issues with standby mode and it seemed this was necessary to keep properly checking for presence. (This might be fixable in the future).

While a tag is active, the app reads from it every 200 ms.
After several failed reads in a row (configurable), it counts the tag as gone annd begins polling for a new one.

### Code layout
| Path | What |
|---|---|
| `app/` | Tracker app: main loop, settings (`config.h`), database |
| `pn7160/` | PN7160 driver |
| `nci/` | Encodes and decodes NCI messages |
| `hal/` | SPI, GPIO and the status socket |
| `web/` | Flask server and web page |
| `systemd/` | Boot service |
| `tools/` | Setup and deploy scripts |
| `platforms/`, `toolchains/` | Bazel cross-compile setup for the Pi |

## Raspberry Pi Setup
1. Install Ubuntu Server 20.04 (64-bit) on the Pi and attach the evaluation kit
   (see AN12991).
2. On your dev machine, add the Pi to `~/.ssh/config`:
   ```
   Host nfcpi
     HostName <pi-address>
     User ubuntu
   ```
   Then copy your SSH key to it, so you aren't asked for a password each time.
   If you don't have a key yet, run `ssh-keygen` first.
   ```bash
   ssh-copy-id nfcpi
   ```
3. Install what the Pi needs and give your user access to the reader. This asks
   for your sudo password on the Pi.
   ```bash
   tools/deploy.sh nfcpi setup
   ```

## Build and Deploy
Build on an x86-64 Ubuntu 20.04 machine with
[Bazelisk](https://github.com/bazelbuild/bazelisk) or Bazel 9 installed. Use the
same Ubuntu release as the Pi, because the app uses the Pi's own C and C++
libraries. (In future will update for cross-os compilation)
```bash
sudo apt install g++-aarch64-linux-gnu rsync
```

The commands below build the app and copy it to the Pi before starting it. The
web page is at `http://<pi-address>:8080`.

### As a service (recommended)
Starts the tracker and the web page now and at every boot, and restarts them if
they crash. Run it again to deploy a code change.
```bash
tools/deploy.sh nfcpi service

ssh nfcpi systemctl status nfc-phone-tracker
ssh nfcpi journalctl -u nfc-phone-tracker -f        # follow the log
ssh -t nfcpi sudo systemctl stop nfc-phone-tracker
```
After a reboot, the service waits for the clock to sync, so it needs internet to
start.

### Without the service
Stop the service first, because only one copy can use the reader.
```bash
tools/deploy.sh nfcpi               # tracker only, in this terminal

tools/deploy.sh nfcpi start all     # tracker and web page, in the background
tools/deploy.sh nfcpi logs          # follow the tracker's log
tools/deploy.sh nfcpi stop all
```

## AI Tool Disclosure/Rants
I used claude to help me throughout the project, so there are few things that might be a bit shaky, I've reviewed but I'll disclose in advance:

* Claude handled the majority of inline code documentation, so future me would not struggle to remember the APIs I designed and what they do.
* Claude wrote the gpio/spi/fd rasp pi linux drivers, I've written these in the past, and I couldn't find a low bloat one to pull in. So i had claude sketch those out.
* I frankly did not like the publicly available NFC chip drivers for this model, felt like they were so overbloated and not what I needed... the docs however were awful, so I wrote like 50% of the code, psuedocode what was missing/couldn't interpret with the docs and pointed them at claude and did some iterations on missing things (I.e expected command payloads, return payloads etc.) We got there... Honestly as someone who has constantly combed through these type of docs, this is maybe one of the better uses of AI and saved me a lot of sanity in spi packet hell.
* I hate the way Claude writes C++... uses annnoying things like member reference variables and just goes heavy with make things on stack. Obviously many of the drivesr are probably small enough to live on the stack, but yeah I'm a fan of unique_ptr member variables as it shows ownership (top level at the app), can support polymorphism if I ever wind up needing different platforms (redefine an interface and implement for some other embedded linux thing or something) and if it gets large I don't worry about weird stack overflow issues. So whatever, maybe not the best, but works. I wrote like 80% of the C++ for the app, nfc driver etc. and then just used claude in places to clean up per my liking, when I got lazy on refactoring.
* I am really bad nowadays at bazel toolchains, been so long since I've had to, and didn't want to relearn it for this. So I had claude figure that out. It worked, I shipped it.
* Claude helped cleanup my deploy stuff, I have the bad habit of running notes file an doing things manual in hobby projects. So I along the way would have claude automate it. So now it's easy to ever setup a new pi when I accidentally spill water on this one. (It happens, I need to stop using uncapped cups at my desk)
* I don't know javascript, claude did the front end. I didn't check it at all, it worked, chartjs seemed reasonable, and I shopped it.