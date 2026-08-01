# Cheatsheet del día de la entrega

**Reparto:** VM1 = `kernels` (Kernel Memory + Kernel Scheduler + SWAP + IO) · VM2 = `cpu-mem` (Memory Sticks + CPUs).
`arrancar.sh` **compila solo** antes de levantar y **aborta si falla**.

---

## 0. Una vez por máquina

```bash
cd ~/Documents/tp-2026-1c-Enfocado && git pull
ip -4 addr | grep inet          # anotar la IP de cada VM
```

```bash
# EN CADA VM (--yo = la IP de ESA máquina):
bash deploy/ips.sh --km=<IP_VM1> --ks=<IP_VM1> --yo=<IP_PROPIA>
```

**Chequeo rápido:** `ping <IP_otra_VM>` y firewall abierto en **8000** (KM), **9098** (KS), **8001-8004** (sticks).
Si algo no conecta: `sudo ufw disable`.

---

## 1. Las 6 pruebas

En cada prueba: **primero VM1, después VM2.** Cortar con `bash deploy/matar.sh` en las dos.

| # | Prueba | VM1 | VM2 |
|---|--------|-----|-----|
| 1a | **Base** | `bash deploy/correr.sh BASE kernels` | `bash deploy/correr.sh BASE cpu-mem 1` |
| 1b | **Base** (2ª corrida) | `bash deploy/correr.sh BASE kernels MEMORIA_PRE_0.prc` | `bash deploy/correr.sh BASE cpu-mem 1` |
| 2 | **Corto Plazo** | `bash deploy/correr.sh PCP kernels` | `bash deploy/correr.sh PCP cpu-mem 1` |
| 3a | **Memoria** (BEST) | `bash deploy/correr.sh MEMORIA kernels` | `bash deploy/correr.sh MEMORIA cpu-mem 1` |
| 3b | **Memoria** (WORST) | `bash deploy/correr.sh MEMORIA_WORST kernels` | `bash deploy/correr.sh MEMORIA_WORST cpu-mem 1` |
| 4 | **Mediano Plazo** | `bash deploy/correr.sh PMP kernels manual` | `bash deploy/correr.sh PMP cpu-mem 1` |
| 5 | **Herencia** | `bash deploy/correr.sh PHP kernels` | `bash deploy/correr.sh PHP cpu-mem 1` |

**PMP es manual:** en **otra terminal de VM1** → `bash deploy/stdin.sh`, y tipear cuando lo pida.
**PHP tarda ~7 min.**
Si te piden más CPUs, cambiá el `1` final del `cpu-mem`.

---

## 2. Qué mirar en cada una (VM1, `deploy/logs/`)

```bash
grep "finalizó su ejecución" deploy/logs/kernel_scheduler.log
```

| Prueba | Resultado esperado |
|--------|--------------------|
| **Base** | 6/6 SUCCESS · la 2ª corrida: 3 SUCCESS + **1 SEG_FAULT intencional** del script |
| **PCP** | **No terminan todos** (loops infinitos por diseño). Mirar desalojos ↓ |
| **Memoria BEST** | 1/1 SUCCESS, **sin** compactar |
| **Memoria WORST** | 1/1 SUCCESS, **compacta** ↓ |
| **PMP** | 5 procesos: 4 SUCCESS + **1 OUT_OF_MEMORY legítimo** (presión de memoria real) |
| **PHP** | **PID 1 y 2 NO terminan** (inanición, foro #5250). Mirar cambios de prioridad ↓ |

```bash
# PCP: multinivel + quantum
grep -c "Desalojado por fin de quantum" deploy/logs/kernel_scheduler.log
grep "Desalojado por cola más prioritaria" deploy/logs/kernel_scheduler.log
grep "Desalojado por fin de quantum" deploy/logs/kernel_scheduler.log | grep -c "(0)"   # debe dar 0
```

```bash
# MEMORIA_WORST: compactación
grep -E "Inicio de compactación|Fin de compactación" deploy/logs/kernel_scheduler.log
```

```bash
# PMP: ciclo de suspensión completo (las 3 transiciones)
grep "SUSP" deploy/logs/kernel_scheduler.log
```

```bash
# PHP: herencia Y restauración (suben y vuelven)
grep "Cambio de prioridad" deploy/logs/kernel_scheduler.log
```

```bash
# Salud, para cualquiera: los dos deben salir vacíos
grep -h "\[ERROR\]" deploy/logs/*.log
grep -il "core dumped" deploy/logs/*.log
```

---

## 3. Si algo se rompe

```bash
bash deploy/matar.sh                       # en las DOS VMs
bash deploy/compilar.sh --limpio           # make clean + make de los 7
tail -f deploy/logs/*.log                  # ver qué pasa en vivo
```

**Síntomas típicos:**

| Síntoma | Causa |
|---------|-------|
| IO/CPU: `Failed to connect to Kernel Scheduler` | VM1 no levantó todavía, o firewall, o IP mal en `ips.sh` |
| El stick muere al arrancar | falta `IP_ESCUCHA` en su config → correr `ips.sh` con el `--yo` correcto |
| `ERROR: fallo la compilacion de X` | alguien rompió el build: `make -C X` para ver el detalle. **No levanta nada, es a propósito.** |
| KM no encuentra los `.prc` | la carpeta `scripts/` tiene que estar en la **máquina de KM** (VM1) |

---

## 4. Tres respuestas que te van a pedir

- **"No terminaron todos los procesos"** → En PCP hay procesos con **loop infinito a propósito**; lo que se
  evalúa es el desalojo multinivel y que los RR alternen por quantum. En PHP, los PID 1 y 2 quedan en
  **inanición** bajo los de `PHP_3` — es el resultado correcto de CMN sin retroalimentación, confirmado por la
  cátedra en el foro (#5250).
- **"Hay un SEG_FAULT"** → En la 2ª corrida de Base es **intencional**: `MEMORIA_PRE_0.prc` accede fuera de su
  segmento para que se vea que el sistema lo detecta y lo reporta.
- **"Hay un OUT_OF_MEMORY en PMP"** → Es **legítimo**: 4 sticks de 16/16/32/64 y `PMP_4` reserva 4×32. La
  presión de memoria es parte del diseño de la prueba.
