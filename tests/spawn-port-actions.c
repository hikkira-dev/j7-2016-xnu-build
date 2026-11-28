#include <mach/exception_types.h>
#include <mach/mach.h>
#include <mach/task_special_ports.h>
#include <spawn.h>
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

extern int posix_spawnattr_setspecialport_np(posix_spawnattr_t *, mach_port_t, int);
extern int posix_spawnattr_setexceptionports_np(posix_spawnattr_t *, exception_mask_t,
    mach_port_t, exception_behavior_t, thread_state_flavor_t);

static const exception_mask_t test_mask = EXC_MASK_BAD_ACCESS;
static const exception_behavior_t test_behavior = EXCEPTION_DEFAULT | MACH_EXCEPTION_CODES;

static int check_child_ports(void)
{
    mach_port_t self = mach_task_self();
    mach_port_t bootstrap = MACH_PORT_NULL;
    kern_return_t result = task_get_special_port(self, TASK_BOOTSTRAP_PORT, &bootstrap);
    if (result != KERN_SUCCESS || !MACH_PORT_VALID(bootstrap)) {
        fprintf(stderr, "child bootstrap port unavailable (%d)\n", result);
        return 1;
    }

    exception_mask_t masks[EXC_TYPES_COUNT];
    mach_port_t ports[EXC_TYPES_COUNT];
    exception_behavior_t behaviors[EXC_TYPES_COUNT];
    thread_state_flavor_t flavors[EXC_TYPES_COUNT];
    mach_msg_type_number_t count = EXC_TYPES_COUNT;
    result = task_get_exception_ports(self, test_mask, masks, &count, ports, behaviors, flavors);

    int found = 0;
    if (result == KERN_SUCCESS) {
        for (mach_msg_type_number_t i = 0; i < count; i++) {
            if ((masks[i] & test_mask) == test_mask && ports[i] == bootstrap &&
                behaviors[i] == test_behavior && flavors[i] == THREAD_STATE_NONE) {
                found = 1;
            }
            if (MACH_PORT_VALID(ports[i])) {
                mach_port_deallocate(self, ports[i]);
            }
        }
    }
    mach_port_deallocate(self, bootstrap);
    if (!found) {
        fprintf(stderr, "child exception port did not match its assigned bootstrap port (%d)\n", result);
        return 1;
    }
    puts("child verified its bootstrap and exception ports");
    return 0;
}

int main(int argc, char **argv)
{
    if (argc == 2 && strcmp(argv[1], "--child") == 0) {
        return check_child_ports();
    }

    mach_port_t self = mach_task_self();
    mach_port_t queue = MACH_PORT_NULL;
    kern_return_t result = mach_port_allocate(self, MACH_PORT_RIGHT_RECEIVE, &queue);
    if (result != KERN_SUCCESS) {
        fprintf(stderr, "allocate test queue (%d)\n", result);
        return 1;
    }
    result = mach_port_insert_right(self, queue, queue, MACH_MSG_TYPE_MAKE_SEND);
    if (result != KERN_SUCCESS) {
        fprintf(stderr, "insert test queue send right (%d)\n", result);
        mach_port_destroy(self, queue);
        return 1;
    }

    posix_spawnattr_t attributes;
    int error = posix_spawnattr_init(&attributes);
    if (error != 0) {
        fprintf(stderr, "initialize spawn attributes: %s\n", strerror(error));
        mach_port_destroy(self, queue);
        return 1;
    }

    pid_t child = -1;
    char *child_argv[] = { argv[0], "--child", NULL };
    char *child_env[] = { NULL };
    error = posix_spawnattr_setspecialport_np(&attributes, queue, TASK_BOOTSTRAP_PORT);
    if (error == 0) {
        error = posix_spawnattr_setexceptionports_np(&attributes, test_mask, queue,
            test_behavior, THREAD_STATE_NONE);
    }
    if (error == 0) {
        error = posix_spawn(&child, argv[0], NULL, &attributes, child_argv, child_env);
    }
    posix_spawnattr_destroy(&attributes);
    if (error != 0) {
        fprintf(stderr, "spawn test child: %s\n", strerror(error));
        mach_port_destroy(self, queue);
        return 1;
    }

    int status;
    pid_t waited = waitpid(child, &status, 0);
    mach_port_destroy(self, queue);
    if (waited != child) {
        perror("wait for test child");
        return 1;
    }
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        fprintf(stderr, "test child failed (wait status %d)\n", status);
        return 1;
    }
    return 0;
}
