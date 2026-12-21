# Herramientas y dependencias públicas. No contiene nada del juego.
FROM devkitpro/devkita64@sha256:1fc388c3a0d34bd2045a6dadcb1020e069d5f876a187fd705de14b4440c00282
# La base ya trae devkitA64 (gcc 15.2.0), libnx 4.12.0, deko3d 0.5.0, uam y switch-ffmpeg/freetype/harfbuzz/...
RUN apt-get update && apt-get install -y --no-install-recommends \
      python3-pip g++ cmake make libssl-dev zlib1g-dev spirv-cross ffmpeg curl ca-certificates git \
    && rm -rf /var/lib/apt/lists/*
RUN pip3 install --break-system-packages --no-cache-dir \
      pycryptodome==4.8.0 capstone==5.0.9 pyyaml==6.0.5 numpy==2.2.6
COPY versions.env scripts/fetch_deps.sh /opt/gow-setup/
COPY pfsdec/ /opt/gow-setup/pfsdec/
RUN bash /opt/gow-setup/fetch_deps.sh /opt/gow-setup /opt/gow
