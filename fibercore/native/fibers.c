#define _GNU_SOURCE
#include <errno.h>
#include <foundation/runtime.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <ucontext.h>
#include <unistd.h>

#define STACK_SIZE ((size_t)8 * 1024 * 1024)
#define KEPT_STACKS 8

typedef struct ticket {
    uint64_t number;
    uint32_t answer;
    int32_t arrived;
    struct ticket *next;
} ticket;

typedef struct fiber {
    ucontext_t context;
    ucontext_t *back;
    struct fiber *outer;
    void *stack;
    void (*call)(void *);
    void *data;
    void (*destroy)(void *);
    fdn_frame *frames;
    fdn_task *task;
    atomic_uint holders;
    uint64_t awaited;
    uint64_t tickets;
    ticket *open;
    uint32_t answer;
    int32_t paused;
    int32_t woken;
    int32_t ended;
} fiber;

static _Thread_local fiber *running;
static _Thread_local fiber ground = {.holders = 1};
static _Thread_local void *kept[KEPT_STACKS];
static _Thread_local int kept_count;
static _Thread_local uint64_t live;

fdn_task *fdn_task_current_get(void);

static fiber *current(void) {
    return running != NULL ? running : &ground;
}

static fiber *from_handle(uint64_t handle) {
    return (fiber *)(uintptr_t)handle;
}

static void *take_stack(void) {
    if (kept_count > 0) {
        return kept[--kept_count];
    }
    void *stack = mmap(NULL, STACK_SIZE, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE | MAP_STACK,
                       -1, 0);
    if (stack == MAP_FAILED) {
        return NULL;
    }
    if (mprotect(stack, (size_t)sysconf(_SC_PAGESIZE), PROT_NONE) != 0) {
        munmap(stack, STACK_SIZE);
        return NULL;
    }
    return stack;
}

static void give_stack(void *stack) {
    if (kept_count < KEPT_STACKS) {
        kept[kept_count++] = stack;
    } else {
        munmap(stack, STACK_SIZE);
    }
}

static void release(fiber *held) {
    if (atomic_fetch_sub(&held->holders, 1) == 1) {
        while (held->open != NULL) {
            ticket *gone = held->open;
            held->open = gone->next;
            free(gone);
        }
        free(held);
    }
}

static void body(uint32_t high, uint32_t low) {
    fiber *self = (fiber *)(((uintptr_t)high << 32) | (uintptr_t)low);
    self->call(self->data);
    self->destroy(self->data);
    self->ended = 1;
    setcontext(self->back);
}

static void enter(fiber *target) {
    ucontext_t here;
    fdn_frame *frames = fdn_frame_current_slot;
    int error = errno;
    target->back = &here;
    target->outer = running;
    target->task = fdn_task_current_get();
    fdn_frame_current_slot = target->frames;
    running = target;
    swapcontext(&here, &target->context);
    running = target->outer;
    target->frames = fdn_frame_current_slot;
    fdn_frame_current_slot = frames;
    errno = error;
    if (target->ended) {
        give_stack(target->stack);
        target->stack = NULL;
        --live;
        release(target);
    }
}

int32_t sinty_fiber_start(void *call, void *data, void *destroy) {
    fiber *made = calloc(1, sizeof *made);
    if (made == NULL) {
        return -1;
    }
    made->stack = take_stack();
    if (made->stack == NULL || getcontext(&made->context) != 0) {
        if (made->stack != NULL) {
            give_stack(made->stack);
        }
        free(made);
        return -1;
    }
    atomic_init(&made->holders, 1);
    made->call = (void (*)(void *))call;
    made->data = data;
    made->destroy = (void (*)(void *))destroy;
    made->context.uc_stack.ss_sp = made->stack;
    made->context.uc_stack.ss_size = STACK_SIZE;
    made->context.uc_link = NULL;
    uintptr_t address = (uintptr_t)made;
    makecontext(&made->context, (void (*)(void))body, 2, (uint32_t)(address >> 32), (uint32_t)address);
    ++live;
    enter(made);
    return 0;
}

uint64_t sinty_fiber_current(void) {
    return (uint64_t)(uintptr_t)current();
}

uint64_t sinty_fiber_live(void) {
    return live;
}

uint64_t sinty_fiber_retain(uint64_t handle) {
    atomic_fetch_add(&from_handle(handle)->holders, 1);
    return handle;
}

void sinty_fiber_release(uint64_t handle) {
    release(from_handle(handle));
}

uint64_t sinty_fiber_ticket(void) {
    fiber *self = current();
    ticket *made = calloc(1, sizeof *made);
    if (made == NULL) {
        return 0;
    }
    made->number = ++self->tickets;
    made->next = self->open;
    self->open = made;
    return made->number;
}

int32_t sinty_fiber_ready(uint64_t number) {
    fiber *self = current();
    if (number != 0) {
        ticket **place = &self->open;
        while (*place != NULL && (*place)->number != number) {
            place = &(*place)->next;
        }
        ticket *found = *place;
        if (found == NULL) {
            return 1;
        }
        if (!found->arrived) {
            return 0;
        }
        self->answer = found->answer;
        *place = found->next;
        free(found);
        return 1;
    }
    int32_t woken = self->woken;
    self->woken = 0;
    return woken;
}

uint32_t sinty_fiber_answer(void) {
    return current()->answer;
}

int32_t sinty_fiber_inside(void) {
    return running != NULL && running->task == fdn_task_current_get();
}

int32_t sinty_fiber_pause(uint64_t number) {
    fiber *self = running;
    if (self == NULL || self->task != fdn_task_current_get()) {
        return 0;
    }
    int error = errno;
    self->awaited = number;
    self->paused = 1;
    swapcontext(&self->context, self->back);
    errno = error;
    return 1;
}

void sinty_fiber_resume(uint64_t handle, uint64_t number, uint32_t answer) {
    fiber *target = from_handle(handle);
    if (target->ended) {
        return;
    }
    if (number == 0) {
        target->woken = 1;
    } else {
        ticket *found = target->open;
        while (found != NULL && found->number != number) {
            found = found->next;
        }
        if (found == NULL || found->arrived) {
            return;
        }
        found->arrived = 1;
        found->answer = answer;
    }
    if (target->paused && target->awaited == number) {
        target->paused = 0;
        enter(target);
    }
}

int32_t sinty_fiber_frames_inside(void) {
    const fiber *self = running;
    int32_t count = 0;
    if (self == NULL) {
        return -1;
    }
    for (const fdn_frame *frame = fdn_frame_current_slot; frame != NULL; frame = frame->previous) {
        const char *address = (const char *)frame;
        if (address < (const char *)self->stack || address >= (const char *)self->stack + STACK_SIZE) {
            return -1;
        }
        ++count;
    }
    return count;
}
