#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include <pthread.h>
#include <commons/collections/list.h>
#include <commons/collections/queue.h>

typedef enum { NEW, READY, EXEC, BLOCK, EXIT_ST } t_estado;

typedef struct {
    uint32_t pid;
    uint32_t prioridad;
    uint32_t prioridad_original;
    t_estado estado_actual;
} t_pcb;

typedef struct {
    char* nombre;
    int valor;
    uint32_t pid_duenio;
    t_queue* cola_bloqueados;
} t_mutex_simulado;

static void aplicar_herencia_prioridad(t_pcb* duenio, t_pcb* solicitante) {
    if (solicitante->prioridad < duenio->prioridad) {
        duenio->prioridad = solicitante->prioridad;
    }
}

static void restaurar_prioridad(t_pcb* pcb, t_list* otros_mutexes_poseidos) {
    uint32_t mejor = pcb->prioridad_original;

    for (int i = 0; i < list_size(otros_mutexes_poseidos); i++) {
        t_mutex_simulado* m = list_get(otros_mutexes_poseidos, i);
        if (m->pid_duenio == pcb->pid) {
            t_list* esperantes = m->cola_bloqueados->elements;
            for (int j = 0; j < list_size(esperantes); j++) {
                t_pcb* esperando = list_get(esperantes, j);
                if (esperando->prioridad < mejor) {
                    mejor = esperando->prioridad;
                }
            }
        }
    }

    pcb->prioridad = mejor;
}

static t_pcb* hacer_pcb(uint32_t pid, uint32_t prioridad) {
    t_pcb* p = malloc(sizeof(t_pcb));
    p->pid = pid;
    p->prioridad = prioridad;
    p->prioridad_original = prioridad;
    p->estado_actual = NEW;
    return p;
}

static t_mutex_simulado* hacer_mutex(char* nombre) {
    t_mutex_simulado* m = malloc(sizeof(t_mutex_simulado));
    m->nombre = strdup(nombre);
    m->valor = 1;
    m->pid_duenio = -1;
    m->cola_bloqueados = queue_create();
    return m;
}

static void destruir_mutex(t_mutex_simulado* m) {
    free(m->nombre);
    queue_destroy(m->cola_bloqueados);
    free(m);
}

static int test_ok = 0;
static int test_total = 0;

static void test_pass(const char* nombre) {
    test_ok++;
    printf("  %-60s OK\n", nombre);
}

void test_herencia_basica() {
    printf("\n[HERENCIA] Caso basico: alta prioridad espera mutex de baja\n");

    test_total++;
    {
        t_pcb* duenio = hacer_pcb(1, 5);
        t_pcb* solicitante = hacer_pcb(2, 1);

        aplicar_herencia_prioridad(duenio, solicitante);

        assert(duenio->prioridad == 1);
        assert(duenio->prioridad_original == 5);

        free(duenio); free(solicitante);
    }
    test_pass("Duenio prio 5 hereda prio 1 del solicitante");

    test_total++;
    {
        t_pcb* duenio = hacer_pcb(1, 2);
        t_pcb* solicitante = hacer_pcb(2, 4);

        aplicar_herencia_prioridad(duenio, solicitante);

        assert(duenio->prioridad == 2);

        free(duenio); free(solicitante);
    }
    test_pass("Solicitante prio 4 NO cambia duenio prio 2");

    test_total++;
    {
        t_pcb* duenio = hacer_pcb(1, 3);
        t_pcb* solicitante = hacer_pcb(2, 3);

        aplicar_herencia_prioridad(duenio, solicitante);

        assert(duenio->prioridad == 3);

        free(duenio); free(solicitante);
    }
    test_pass("Misma prioridad no cambia nada");
}

void test_herencia_transitiva() {
    printf("\n[HERENCIA] Multiples solicitantes\n");

    test_total++;
    {
        t_pcb* duenio = hacer_pcb(1, 5);
        t_pcb* sol_media = hacer_pcb(2, 3);
        t_pcb* sol_alta = hacer_pcb(3, 0);

        aplicar_herencia_prioridad(duenio, sol_media);
        assert(duenio->prioridad == 3);

        aplicar_herencia_prioridad(duenio, sol_alta);
        assert(duenio->prioridad == 0);
        assert(duenio->prioridad_original == 5);

        free(duenio); free(sol_media); free(sol_alta);
    }
    test_pass("Dos solicitantes sucesivos: la mas alta gana");
}

void test_restauracion_simple() {
    printf("\n[RESTAURACION] Vuelve a prioridad original\n");

    test_total++;
    {
        t_pcb* pcb = hacer_pcb(1, 5);
        pcb->prioridad = 0;

        t_list* sin_mutexes = list_create();
        restaurar_prioridad(pcb, sin_mutexes);

        assert(pcb->prioridad == 5);

        list_destroy(sin_mutexes);
        free(pcb);
    }
    test_pass("Sin otros mutexes: vuelve a prioridad_original (5)");
}

void test_restauracion_con_otros_mutexes() {
    printf("\n[RESTAURACION] Con otros mutexes poseidos\n");

    test_total++;
    {
        t_pcb* pcb = hacer_pcb(1, 5);
        pcb->prioridad = 0;

        t_mutex_simulado* otro_mutex = hacer_mutex("MX_B");
        otro_mutex->valor = 0;
        otro_mutex->pid_duenio = 1;

        t_pcb* esperando = hacer_pcb(10, 2);
        queue_push(otro_mutex->cola_bloqueados, esperando);

        t_list* mutexes_poseidos = list_create();
        list_add(mutexes_poseidos, otro_mutex);

        restaurar_prioridad(pcb, mutexes_poseidos);

        assert(pcb->prioridad == 2);

        list_destroy(mutexes_poseidos);
        free(pcb); free(esperando);
        destruir_mutex(otro_mutex);
    }
    test_pass("Otro mutex con bloqueado prio 2: se queda en prio 2");

    test_total++;
    {
        t_pcb* pcb = hacer_pcb(1, 5);
        pcb->prioridad = 0;

        t_mutex_simulado* otro_mutex = hacer_mutex("MX_C");
        otro_mutex->valor = 0;
        otro_mutex->pid_duenio = 1;

        t_list* mutexes_poseidos = list_create();
        list_add(mutexes_poseidos, otro_mutex);

        restaurar_prioridad(pcb, mutexes_poseidos);

        assert(pcb->prioridad == 5);

        list_destroy(mutexes_poseidos);
        free(pcb);
        destruir_mutex(otro_mutex);
    }
    test_pass("Otro mutex sin bloqueados: vuelve a original (5)");

    test_total++;
    {
        t_pcb* pcb = hacer_pcb(1, 5);
        pcb->prioridad = 0;

        t_mutex_simulado* mx_a = hacer_mutex("MX_A");
        mx_a->valor = 0;
        mx_a->pid_duenio = 1;
        t_pcb* esp_a = hacer_pcb(10, 3);
        queue_push(mx_a->cola_bloqueados, esp_a);

        t_mutex_simulado* mx_b = hacer_mutex("MX_B");
        mx_b->valor = 0;
        mx_b->pid_duenio = 1;
        t_pcb* esp_b = hacer_pcb(11, 1);
        queue_push(mx_b->cola_bloqueados, esp_b);

        t_list* mutexes = list_create();
        list_add(mutexes, mx_a);
        list_add(mutexes, mx_b);

        restaurar_prioridad(pcb, mutexes);

        assert(pcb->prioridad == 1);

        list_destroy(mutexes);
        free(pcb); free(esp_a); free(esp_b);
        destruir_mutex(mx_a); destruir_mutex(mx_b);
    }
    test_pass("Dos mutexes con prio 3 y 1: se queda en prio 1");

    test_total++;
    {
        t_pcb* pcb = hacer_pcb(1, 5);
        pcb->prioridad = 0;

        t_mutex_simulado* mx = hacer_mutex("MX_D");
        mx->valor = 0;
        mx->pid_duenio = 1;

        t_pcb* esp_frente = hacer_pcb(20, 4);
        t_pcb* esp_fondo = hacer_pcb(21, 1);
        queue_push(mx->cola_bloqueados, esp_frente);
        queue_push(mx->cola_bloqueados, esp_fondo);

        t_list* mutexes = list_create();
        list_add(mutexes, mx);

        restaurar_prioridad(pcb, mutexes);

        assert(pcb->prioridad == 1);

        list_destroy(mutexes);
        free(pcb); free(esp_frente); free(esp_fondo);
        destruir_mutex(mx);
    }
    test_pass("Cola con frente prio 4 y fondo prio 1: se queda en prio 1");
}

void test_flujo_completo() {
    printf("\n[FLUJO] Lock -> herencia -> unlock -> restauracion\n");

    test_total++;
    {
        t_pcb* duenio = hacer_pcb(1, 5);
        t_mutex_simulado* mx = hacer_mutex("MX");
        mx->valor = 0;
        mx->pid_duenio = 1;

        t_pcb* solicitante = hacer_pcb(2, 1);
        solicitante->estado_actual = BLOCK;
        queue_push(mx->cola_bloqueados, solicitante);
        aplicar_herencia_prioridad(duenio, solicitante);

        assert(duenio->prioridad == 1);

        queue_pop(mx->cola_bloqueados);
        mx->pid_duenio = solicitante->pid;
        t_list* sin_otros = list_create();
        restaurar_prioridad(duenio, sin_otros);

        assert(duenio->prioridad == 5);
        assert(duenio->prioridad_original == 5);

        list_destroy(sin_otros);
        free(duenio); free(solicitante);
        destruir_mutex(mx);
    }
    test_pass("Lock hereda prio 1, unlock restaura a prio 5");
}

int main() {
    printf("========================================\n");
    printf("  TDD: Herencia de Prioridades (Mutex)\n");
    printf("========================================\n");

    test_herencia_basica();
    test_herencia_transitiva();
    test_restauracion_simple();
    test_restauracion_con_otros_mutexes();
    test_flujo_completo();

    printf("\n========================================\n");
    printf("  RESULTADO: %d/%d tests pasaron\n", test_ok, test_total);
    printf("========================================\n");
    return (test_ok == test_total) ? 0 : 1;
}
