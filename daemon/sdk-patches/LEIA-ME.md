# Mudanças no ps4-payload-sdk

O serviço de fundo é compilado com o [ps4-payload-sdk](https://github.com/ps4-payload-dev/sdk) (GPL-3.0, John Törnblom), a partir do
commit `ec40489`, com as mudanças de `ps4-payload-sdk-ps4dm.patch`:

- **Firmware 14.05** (`crt/kernel.c`, `crt/patch.c`): endereços do kernel, com base no
  [Scene-Collective/ps4-payload-sdk](https://github.com/Scene-Collective/ps4-payload-sdk) (`eca4c7ca69`).
- **Registro da partida** (`crt/crt.c`): as etapas antes do `main()` vão para `/data/ps4dm/daemon-boot.txt`.

Para aplicar, na pasta do SDK: `patch -p1 < ps4-payload-sdk-ps4dm.patch`. Depois compile e instale o SDK.

🇺🇸 The background service is built with ps4-payload-sdk (commit `ec40489`) plus this patch: firmware 14.05 support and a small record
of the stages before `main()`.
