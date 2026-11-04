#ifndef TASK_H
#define TASK_H

typedef void (*task_routine_t)(void *userdata);
typedef void *task_handle_t;
typedef task_handle_t task_id_t;

#define TASK_INVALID_ID ((task_id_t)0)

void task_init(void);
task_handle_t task_add(short delay, short slice, task_routine_t routine,
                       void *user_data);
void task_refresh(task_handle_t handle);
void task_remove(task_handle_t handle);
void task_check(void);

#endif
