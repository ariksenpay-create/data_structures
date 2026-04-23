#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <time.h>
#include <ctype.h>



/*
    Задача:
    Определить, посещал ли король одну и ту же клетку дважды.

    Мы считаем, что король стартует из (0, 0),
    и стартовая клетка тоже считается посещённой.
*/

typedef struct {
    long long x;
    long long y;
} Position;

typedef struct {
    int dx;
    int dy;
} Step;

/* -------------------- Общие вспомогательные функции -------------------- */

static int same_pos(Position a, Position b) {
    return a.x == b.x && a.y == b.y;
}

/* Хорошая 64-битная функция перемешивания для хеша */
static uint64_t splitmix64(uint64_t x) {
    x += 0x9e3779b97f4a7c15ULL;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
    return x ^ (x >> 31);
}

/* Хеш пары координат */
static size_t hash_pos(Position p) {
    uint64_t hx = splitmix64((uint64_t)p.x);
    uint64_t hy = splitmix64((uint64_t)p.y ^ 0x9e3779b97f4a7c15ULL);
    return (size_t)(hx ^ (hy + 0x9e3779b97f4a7c15ULL + (hx << 6) + (hx >> 2)));
}

/* Следующая степень двойки >= x */
static size_t next_power_of_two(size_t x) {
    size_t p = 1;
    while (p < x) {
        p <<= 1;
    }
    return p;
}

static double now_seconds(void) {
    return (double)clock() / CLOCKS_PER_SEC;
}

/* Преобразуем строку хода в приращение координат */
static int parse_move(const char *s, Step *step) {
    if (strcmp(s, "U") == 0)  { step->dx = 0;  step->dy = 1;  return 1; }
    if (strcmp(s, "D") == 0)  { step->dx = 0;  step->dy = -1; return 1; }
    if (strcmp(s, "L") == 0)  { step->dx = -1; step->dy = 0;  return 1; }
    if (strcmp(s, "R") == 0)  { step->dx = 1;  step->dy = 0;  return 1; }

    if (strcmp(s, "UL") == 0 || strcmp(s, "LU") == 0) { step->dx = -1; step->dy = 1;  return 1; }
    if (strcmp(s, "UR") == 0 || strcmp(s, "RU") == 0) { step->dx = 1;  step->dy = 1;  return 1; }
    if (strcmp(s, "DL") == 0 || strcmp(s, "LD") == 0) { step->dx = -1; step->dy = -1; return 1; }
    if (strcmp(s, "DR") == 0 || strcmp(s, "RD") == 0) { step->dx = 1;  step->dy = -1; return 1; }

    return 0; /* Некорректный ход */
}

// A) Массив: хеш-таблица с открытой адресацией

typedef struct {
    Position *keys;       /* сами координаты */
    unsigned char *used;  /* занята ли ячейка */
    size_t cap;           /* размер таблицы (степень двойки) */
} ArrayHashSet;

static int array_set_init(ArrayHashSet *set, size_t expected_items) {
    set->cap = next_power_of_two(expected_items * 2 + 1); /* load factor <= 0.5 */
    set->keys = (Position *)malloc(set->cap * sizeof(Position));
    set->used = (unsigned char *)calloc(set->cap, sizeof(unsigned char));

    if (!set->keys || !set->used) {
        free(set->keys);
        free(set->used);
        set->keys = NULL;
        set->used = NULL;
        return 0;
    }
    return 1;
}

static void array_set_destroy(ArrayHashSet *set) {
    free(set->keys);
    free(set->used);
    set->keys = NULL;
    set->used = NULL;
    set->cap = 0;
}


static int array_set_contains_or_insert(ArrayHashSet *set, Position p) {
    size_t mask = set->cap - 1;
    size_t i = hash_pos(p) & mask;

    while (set->used[i]) {
        if (same_pos(set->keys[i], p)) {
            return 1; /* нашли повтор */
        }
        i = (i + 1) & mask; /* линейное пробирование */
    }

    set->used[i] = 1;
    set->keys[i] = p;
    return 0;
}

static int solve_array_hash(int n, const Step *steps) {
    ArrayHashSet set;
    Position cur = {0, 0};

    if (!array_set_init(&set, (size_t)n + 1)) {
        return -1;
    }

    /* стартовая клетка уже посещена */
    array_set_contains_or_insert(&set, cur);

    for (int i = 0; i < n; ++i) {
        cur.x += steps[i].dx;
        cur.y += steps[i].dy;

        if (array_set_contains_or_insert(&set, cur)) {
            array_set_destroy(&set);
            return 1; /* повтор нашли */
        }
    }

    array_set_destroy(&set);
    return 0; /* повторов нет */
}

//Б) Связанный список: хеш-таблица с цепочками

typedef struct Node {
    Position key;
    struct Node *next;
} Node;

typedef struct {
    Node **buckets; //массив указателей на головы списков
    size_t cap;
} ListHashSet;

static int list_set_init(ListHashSet *set, size_t expected_items) {
    set->cap = next_power_of_two(expected_items * 2 + 1);
    set->buckets = (Node **)calloc(set->cap, sizeof(Node *));
    return set->buckets != NULL;
}

static void list_set_destroy(ListHashSet *set) {
    if (!set->buckets) {
        return;
    }

    for (size_t i = 0; i < set->cap; ++i) {
        Node *cur = set->buckets[i];
        while (cur) {
            Node *next = cur->next;
            free(cur);
            cur = next;
        }
    }

    free(set->buckets);
    set->buckets = NULL;
    set->cap = 0;
}

static int list_set_contains_or_insert(ListHashSet *set, Position p) {
    size_t i = hash_pos(p) & (set->cap - 1);

    for (Node *cur = set->buckets[i]; cur != NULL; cur = cur->next) {
        if (same_pos(cur->key, p)) {
            return 1; /* повтор нашли */
        }
    }

    Node *node = (Node *)malloc(sizeof(Node));
    if (!node) {
        return -1;
    }

    node->key = p;
    node->next = set->buckets[i];
    set->buckets[i] = node;

    return 0;
}

static int solve_list_hash(int n, const Step *steps) {
    ListHashSet set;
    Position cur = {0, 0};

    if (!list_set_init(&set, (size_t)n + 1)) {
        return -1;
    }

    if (list_set_contains_or_insert(&set, cur) < 0) {
        list_set_destroy(&set);
        return -1;
    }

    for (int i = 0; i < n; ++i) {
        cur.x += steps[i].dx;
        cur.y += steps[i].dy;

        int r = list_set_contains_or_insert(&set, cur);
        if (r < 0) {
            list_set_destroy(&set);
            return -1;
        }
        if (r == 1) {
            list_set_destroy(&set);
            return 1;
        }
    }

    list_set_destroy(&set);
    return 0;
}

//В) Стандартная библиотека C: qsort

/*
    Идея:
    1. Сохраняем ВСЕ посещённые позиции в массив.
    2. Сортируем массив стандартной функцией qsort.
    3. Если после сортировки есть два одинаковых соседних элемента,
       значит король был в одной клетке минимум дважды.
*/

static Position *build_positions(int n, const Step *steps) {
    Position *arr = (Position *)malloc(((size_t)n + 1) * sizeof(Position));
    if (!arr) {
        return NULL;
    }

    Position cur = {0, 0};
    arr[0] = cur;

    for (int i = 0; i < n; ++i) {
        cur.x += steps[i].dx;
        cur.y += steps[i].dy;
        arr[i + 1] = cur;
    }

    return arr;
}

static int cmp_position(const void *a, const void *b) {
    const Position *p1 = (const Position *)a;
    const Position *p2 = (const Position *)b;

    if (p1->x < p2->x) return -1;
    if (p1->x > p2->x) return 1;
    if (p1->y < p2->y) return -1;
    if (p1->y > p2->y) return 1;
    return 0;
}

static int solve_stdlib_qsort(int n, const Step *steps) {
    Position *arr = build_positions(n, steps);
    if (!arr) {
        return -1;
    }

    qsort(arr, (size_t)n + 1, sizeof(Position), cmp_position);

    for (int i = 1; i <= n; ++i) {
        if (same_pos(arr[i - 1], arr[i])) {
            free(arr);
            return 1;
        }
    }

    free(arr);
    return 0;
}


int main(void) {
    #ifdef _WIN32
        system("chcp 65001 > nul");
    #endif
    int n;

    if (scanf("%d", &n) != 1 || n < 0) {
        fprintf(stderr, "Ошибка: некорректное значение N.\n");
        return 1;
    }

    Step *steps = NULL;
    if (n > 0) {
        steps = (Step *)malloc((size_t)n * sizeof(Step));
        if (!steps) {
            fprintf(stderr, "Ошибка: не удалось выделить память под ходы.\n");
            return 1;
        }
    }

    for (int i = 0; i < n; ++i) {
        char buf[16];

        if (scanf("%15s", buf) != 1) {
            fprintf(stderr, "Ошибка: не удалось прочитать ход %d.\n", i + 1);
            free(steps);
            return 1;
        }

        for (int j = 0; buf[j] != '\0'; ++j) {
            buf[j] = (char)toupper((unsigned char)buf[j]);
        }

        if (!parse_move(buf, &steps[i])) {
            fprintf(stderr, "Ошибка: неизвестный ход \"%s\".\n", buf);
            free(steps);
            return 1;
        }
    }

    double t0, t1;
    double time_a, time_b, time_c;
    int ans_a, ans_b, ans_c;

    t0 = now_seconds();
    ans_a = solve_array_hash(n, steps);
    t1 = now_seconds();
    time_a = t1 - t0;

    t0 = now_seconds();
    ans_b = solve_list_hash(n, steps);
    t1 = now_seconds();
    time_b = t1 - t0;

    t0 = now_seconds();
    ans_c = solve_stdlib_qsort(n, steps);
    t1 = now_seconds();
    time_c = t1 - t0;

    free(steps);

    if (ans_a < 0 || ans_b < 0 || ans_c < 0) {
        fprintf(stderr, "Ошибка: одной из реализаций не хватило памяти.\n");
        return 1;
    }

    if (ans_a != ans_b || ans_a != ans_c) {
        fprintf(stderr, "Предупреждение: реализации дали разные ответы.\n");
    }

    printf("Результаты:\n");
    printf("A) Массив (хеш-таблица, открытая адресация): %s, время = %.6f сек\n",
           ans_a ? "YES" : "NO", time_a);
    printf("Б) Связанный список (хеш-таблица с цепочками): %s, время = %.6f сек\n",
           ans_b ? "YES" : "NO", time_b);
    printf("В) Стандартная библиотека C (qsort): %s, время = %.6f сек\n",
           ans_c ? "YES" : "NO", time_c);

    printf("\nИтог: %s\n",
           ans_a ? "король побывал дважды на одном и том же поле"
                 : "повторных посещений не было");


    printf("\nДубянская Кира 090304-РПИа-о25");

    return 0;
}