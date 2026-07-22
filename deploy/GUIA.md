# Deploy del TP — guía rápida (para la entrega)

Corre en **≥2 máquinas** (requisito duro). La topología la decide el ayudante el día D:
puede pedir 2 máquinas o un módulo por PC. **El sistema soporta cualquier reparto.**

> **Relación con `so-deploy`** (día de la entrega): las IPs las podés poner con **so-deploy** (que
> además clona y compila). `correr.sh` **solo aplica los parámetros de la prueba** — NO toca las IPs.
> Así no se pisan: so-deploy (o `ips.sh`) es dueño de las IPs; `correr.sh` de los parámetros.
> Flujo del día D por máquina:  **so-deploy** (clone + compile + IPs)  →  `correr.sh <PRUEBA> <rol>`.
>
> Para practicar sin so-deploy, usá `ips.sh` (más simple que los `-c=` de so-deploy) y listo.

## La idea: solo hay 3 IPs

Sin importar cuántas PCs, solo importan 3 IPs: dónde corre **KM**, dónde corre **KS**, y la
IP **propia** de cada máquina (para los sticks que corran ahí).

## Solo 2 comandos por máquina

```
ips.sh   (una vez)  →  correr.sh <PRUEBA> <lo-que-corre-esta-PC>   (cada prueba)
```

### Paso 0 — Clonar y compilar (en CADA máquina, una vez)
```bash
git clone https://github.com/sisoputnfrba/tp-2026-1c-Enfocado.git   # usuario + PAT
cd tp-2026-1c-Enfocado && git checkout fix/logs-y-mejoras
make -C utils && for m in kernel_memory kernel_scheduler memory_stick swap cpu io; do make -C $m clean && make -C $m; done
```

### Paso 1 — IPs (una vez por máquina)
Mismo `--km` y `--ks` en todas; `--yo` es la IP de ESA máquina:
```bash
bash deploy/ips.sh --km=IP_KM --ks=IP_KS --yo=IP_ESTA_PC
```

### Paso 2 — Correr una prueba (configura + arranca, en un comando)
El 2º argumento es **qué corre ESTA PC** (lo decide el ayudante). Arrancar **KM y KS primero**.
```bash
bash deploy/correr.sh BASE km        # esta PC: solo Kernel Memory
bash deploy/correr.sh BASE ks        # esta PC: solo Kernel Scheduler
bash deploy/correr.sh BASE swap      # esta PC: solo SWAP
bash deploy/correr.sh BASE io        # esta PC: solo IO
bash deploy/correr.sh BASE sticks    # esta PC: los Memory Sticks
bash deploy/correr.sh BASE cpu 1     # esta PC: una CPU (otra PC -> cpu 2, id DISTINTO)
```
Atajos para **2 máquinas**:
```bash
bash deploy/correr.sh BASE kernels     # KM + KS + SWAP + IO juntos
bash deploy/correr.sh BASE cpu-mem 1   # Memory Sticks + 1 CPU
```

`correr.sh` deja la config exacta de la prueba (algoritmo, quantum, memoria, sticks) y arranca
solo lo que le pediste. El `.prc` lo elige solo según la prueba; no hace falta tipearlo.

### Ejemplo: el ayudante pide 5 PCs (un módulo por PC), prueba PCP
| PC | Una vez | Correr |
|---|---|---|
| PC1 (KM) | `ips.sh --km=IP1 --ks=IP2 --yo=IP1` | `correr.sh PCP km` |
| PC2 (KS) | `ips.sh --km=IP1 --ks=IP2 --yo=IP2` | `correr.sh PCP ks` |
| PC3 (SWAP) | `ips.sh --km=IP1 --ks=IP2 --yo=IP3` | `correr.sh PCP swap` |
| PC4 (sticks) | `ips.sh --km=IP1 --ks=IP2 --yo=IP4` | `correr.sh PCP io` + `correr.sh PCP sticks` |
| PC5 (CPU) | `ips.sh --km=IP1 --ks=IP2 --yo=IP5` | `correr.sh PCP cpu 1` |

### Ejemplo: 2 máquinas, prueba BASE
| | VM kernels (.101) | VM cpu-mem (.102) |
|---|---|---|
| Una vez | `ips.sh --km=..101 --ks=..101 --yo=..101` | `ips.sh --km=..101 --ks=..101 --yo=..102` |
| Correr | `correr.sh BASE kernels` | `correr.sh BASE cpu-mem 1` |

## Todo en una sola PC (para practicar sin las VMs)
Levanta TODOS los módulos localmente con un comando:
```bash
bash deploy/ips.sh --local          # usa 127.0.0.1
bash deploy/correr.sh BASE todo     # KM+KS+SWAP+IO+Sticks+CPU
bash deploy/correr.sh BASE todo 4   # ...con 4 CPUs
```
Sirve para cualquier prueba (`correr.sh PMP todo`, etc.). Para el STDIN a mano: `correr.sh PMP todo manual` + `stdin.sh`.

## Cambiar de prueba
`matar.sh` en TODAS las máquinas → `correr.sh <OTRA> <rol>` en cada una. Las IPs quedan puestas
(no se vuelve a correr `ips.sh`).

## STDIN a mano (PMP: "ingresar un texto en cada pedido")
Por defecto el STDIN se alimenta solo (para correr sin atender). Si querés tipearlo vos, agregá
`manual` y usá `stdin.sh` en otra terminal de la máquina del IO:
```bash
bash deploy/correr.sh PMP kernels manual   # levanta todo menos el STDIN automático
bash deploy/stdin.sh                        # (otra terminal) pide el texto y lo escribís vos
```
Igual sirve con `io`: `correr.sh PMP io manual` + `stdin.sh`.

## Tabla de pruebas
Cada prueba tiene su config versionada en `deploy/pruebas/<PRUEBA>/` (idéntica al documento).
`correr.sh` la aplica sola; el `.prc` también.

| `<PRUEBA>` | Sticks que arma | Nota |
|---|---|---|
| `BASE` | 256 | Son **2 corridas**: `correr.sh BASE <rol>` y luego, cambiando el script del KS, `correr.sh BASE kernels MEMORIA_PRE_0.prc` |
| `PCP` | 256 | Hay procesos infinitos a propósito (loop) |
| `MEMORIA` | 16 32 64 128 | Repetir con `MEMORIA_WORST` |
| `MEMORIA_WORST` | 16 32 64 128 | `ALLOCATION_STRATEGY=WORST` (compacta) |
| `PMP` | 16 16 32 64 | STDIN a mano (ver abajo); tarda (sleeps largos) |
| `PHP` | 16 16 | Esperar a que solo queden los procesos de PHP_3 (infinitos) |

## Qué revisar que ande
- `swap.log` → `## Conectado a Kernel Memory`
- `ms_8001.log` → `## CPU 1 Conectada`
- `cpu_1.log` → `Conectada al Memory Stick 0 (IP:puerto)`  ← la CPU habla **directo** con el stick
- `kernel_scheduler.log` → procesos corriendo y finalizando (`SUCCESS`, y según el script `SEG_FAULT`/`OUT_OF_MEMORY`)
- **`htop`** en cada máquina → sin esperas activas, sin memory leaks.

Logs en vivo: `tail -f deploy/logs/*.log`  ·  Parar todo (en cada PC): `bash deploy/matar.sh`

> **Motivos de finalización**: es normal que un proceso termine con `SEG_FAULT` u `OUT_OF_MEMORY`
> si su script lo provoca (p. ej. BASE termina con SUCCESS **y** SEG_FAULT). No es un error.

## Gotchas (para no perder tiempo el día D)
- **PAT de GitHub** listo antes de entrar (que expire al día siguiente).
- **`utils` compila primero** (los módulos linkean `libutils.a`).
- Puertos de los módulos **siempre > 1024** (usamos 8000+). SSH por 22.
- `correr.sh` ya crea `swap/tmp` (si falta, swap se cae).
- Si una PC tiene **VPN/Tailscale**, apagarla (bloquea el tráfico entre máquinas).

---
`ips.sh` y `correr.sh` son la interfaz. Por debajo usan `config_maquina.sh` (config + IPs) y
`arrancar.sh` (lanza módulos); podés usarlos sueltos si hace falta, pero para la entrega alcanza
con estos dos.
