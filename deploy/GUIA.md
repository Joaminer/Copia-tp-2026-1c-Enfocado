# Deploy del TP — guía rápida (para la entrega)

Corre en **≥2 máquinas** (requisito duro). La topología la decide el ayudante el día D:
puede pedir 2 máquinas, o una por módulo. **El sistema soporta cualquier reparto.**

## La idea (vale para 2 o para N máquinas)

Sin importar cuántas PCs, solo hay **3 anclas de IP**:
- dónde corre **KM** (Kernel Memory)
- dónde corre **KS** (Kernel Scheduler)
- la IP **propia** de cada máquina (para los Memory Sticks que corran ahí)

Todo se maneja con 3 scripts en `deploy/`: `config_maquina.sh` (setea IPs), `arrancar.sh`
(levanta módulos con logs), `matar.sh` (frena todo).

## Paso 1 — Clonar y compilar (en CADA máquina)
```bash
git clone https://github.com/sisoputnfrba/tp-2026-1c-Enfocado.git    # usuario + PAT
cd tp-2026-1c-Enfocado && git checkout fix/logs-y-mejoras
make -C utils && for m in kernel_memory kernel_scheduler memory_stick swap cpu io; do make -C $m clean && make -C $m; done
```

## Paso 2 — Configurar (en CADA máquina)
Mismo `--km-ip` y `--ks-ip` en todas; cambia `--self-ip` (la IP de esa máquina). El
`--prueba` deja **todos los parámetros de esa prueba** (algoritmo, quantum, colas,
`SEGMENT_MAX_SIZE`, `ALLOCATION_STRATEGY`, delays y sticks) — no hay que tocar ningún
`.config` a mano:
```bash
bash deploy/config_maquina.sh --km-ip=IP_KM --ks-ip=IP_KS --self-ip=IP_ESTA_PC --prueba=BASE
```
Pruebas válidas: `BASE`, `PCP`, `MEMORIA`, `MEMORIA_WORST`, `PMP`, `PHP`. Al terminar te
imprime el `.prc` que va en Kernel Scheduler. Si querés otros sticks, `--sticks="16 32"` pisa
los de la prueba.

## Paso 3 — Arrancar (KM y KS PRIMERO; cuando levanten, el resto)

### 2 máquinas (lo más común)
```bash
# Máquina 1 (KM+KS+SWAP+IO):
bash deploy/arrancar.sh kernels PLANI_PRE_0.prc "SLEEP STDOUT STDIN"
# Máquina 2 (Sticks + N CPUs):
bash deploy/arrancar.sh cpu-mem 1
```

### 3, 5 o más máquinas (un módulo por PC)
Cada PC configura las IPs (Paso 2) y levanta SOLO su módulo:
```bash
bash deploy/arrancar.sh km                    # PC de Kernel Memory
bash deploy/arrancar.sh ks PLANI_PRE_0.prc    # PC de Kernel Scheduler
bash deploy/arrancar.sh swap                  # PC de SWAP
bash deploy/arrancar.sh io "SLEEP STDOUT STDIN"   # PC de IO
bash deploy/arrancar.sh sticks                # PC de los Memory Sticks
bash deploy/arrancar.sh cpu 1                 # PC de una CPU (id 1)
bash deploy/arrancar.sh cpu 2                 # otra PC con otra CPU -> id DISTINTO
```
> Reglas: arrancar **KM y KS primero**. Si hay varias CPUs en distintas PCs, cada una con un
> **id distinto** (`cpu 1`, `cpu 2`, …). Los sticks van todos en la(s) PC(s) que pusieron en su `--self-ip`.

Logs: `tail -f deploy/logs/*.log`  ·  Parar todo (en cada PC): `bash deploy/matar.sh`

## Qué revisar que ande
- `swap.log` → `## Conectado a Kernel Memory`
- `ms_8001.log` → `## CPU 1 Conectada`
- `cpu_1.log` → `Conectada al Memory Stick 0 (IP:puerto)`  ← la CPU hablando directo con el stick
- `kernel_scheduler.log` → procesos corriendo y `finalizó su ejecución con motivo de SUCCESS`
- **`htop`** en cada máquina → sin esperas activas (nada al 100% ocioso). Sin memory leaks.

## Tabla de pruebas
Cada prueba tiene su set de configs **versionado** en `deploy/pruebas/<PRUEBA>/` (idénticos al
documento de pruebas — se pueden mostrar/auditar). `--prueba` los copia y les superpone las IPs;
solo tenés que arrancar KS con el/los `.prc` de la fila:

| `--prueba=` | Script(s) para `ks`/`kernels` | Sticks que arma |
|---|---|---|
| `BASE` | `PLANI_PRE_0.prc` **y** `MEMORIA_PRE_0.prc` (dos corridas) | 256 |
| `PCP` | `PCP.prc` | 256 |
| `MEMORIA` | `PLANI_MEM.prc` | 16 32 64 128 |
| `MEMORIA_WORST` | `PLANI_MEM.prc` (misma prueba, `ALLOCATION_STRATEGY=WORST`) | 16 32 64 128 |
| `PMP` | `PMP.prc` (ingresar texto en cada pedido de STDIN) | 16 16 32 64 |
| `PHP` | `PHP.prc` | 16 16 |

Al configurar, `config_maquina.sh` te imprime el/los `.prc` a usar. Para cambiar de prueba:
`matar.sh` en todas → `config_maquina.sh --prueba=…` en cada máquina → `arrancar.sh` de nuevo.

> **Motivos de finalización**: es normal que un proceso termine con `SEG_FAULT` u `OUT_OF_MEMORY`
> si su script lo provoca a propósito (BASE termina con SUCCESS **y** SEG_FAULT). No es un error:
> el enunciado pide que finalicen "de acuerdo a las diversas condiciones".

## Gotchas (para no perder tiempo el día D)
- **PAT de GitHub** listo antes de entrar (que expire al día siguiente).
- **`utils` compila primero** (los módulos linkean `libutils.a`).
- Puertos de los módulos **siempre > 1024** (usamos 8000+). SSH por 22.
- `config_maquina.sh --prueba=…` ya deja los parámetros de cada prueba (algoritmo, quantum,
  `SEGMENT_MAX_SIZE`, sticks…). No hace falta editar `.config` a mano.
- `arrancar.sh` ya crea `swap/tmp` (si falta, swap se cae).
- Si usan una PC con **VPN/Tailscale**, apagarla (bloquea el tráfico entre máquinas).
