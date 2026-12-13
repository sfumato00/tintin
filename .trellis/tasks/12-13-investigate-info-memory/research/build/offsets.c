#define main tintin_main_decl
#include "tintin.h"
#undef main
#include <stddef.h>
int offsets_main(void)
{
	printf("sizeof(struct str_data)=%zu\n", sizeof(struct str_data));
	printf("str_data.index=%zu max=%zu len=%zu flags=%zu\n", offsetof(struct str_data, index), offsetof(struct str_data, max), offsetof(struct str_data, len), offsetof(struct str_data, flags));
	printf("tintin_data.memory=%zu\n", offsetof(struct tintin_data, memory));
	printf("tintin_data.dispose_list=%zu dispose_next=%zu event_flags=%zu\n", offsetof(struct tintin_data, dispose_list), offsetof(struct tintin_data, dispose_next), offsetof(struct tintin_data, event_flags));
	printf("listroot.used=%zu size=%zu list=%zu\n", offsetof(struct listroot, used), offsetof(struct listroot, size), offsetof(struct listroot, list));
	printf("memory_data: debug=%zu debug_len=%zu debug_max=%zu stack=%zu stack_len=%zu stack_cap=%zu stack_max=%zu list=%zu list_len=%zu list_max=%zu free=%zu free_len=%zu free_max=%zu size=%zu\n",
		offsetof(struct memory_data, debug), offsetof(struct memory_data, debug_len), offsetof(struct memory_data, debug_max),
		offsetof(struct memory_data, stack), offsetof(struct memory_data, stack_len), offsetof(struct memory_data, stack_cap), offsetof(struct memory_data, stack_max),
		offsetof(struct memory_data, list), offsetof(struct memory_data, list_len), offsetof(struct memory_data, list_max),
		offsetof(struct memory_data, free), offsetof(struct memory_data, free_len), offsetof(struct memory_data, free_max), sizeof(struct memory_data));
	printf("STR_FLAG_STACK=%d STR_FLAG_LIST=%d STR_FLAG_FREE=%d NAME_SIZE=%d BUFFER_SIZE=%d\n", (int) STR_FLAG_STACK, (int) STR_FLAG_LIST, (int) STR_FLAG_FREE, NAME_SIZE, BUFFER_SIZE);
	printf("sizeof(int)=%zu sizeof(long long)=%zu sizeof(void*)=%zu\n", sizeof(int), sizeof(long long), sizeof(void *));
	return 0;
}
struct tintin_data *gtd;
int main(void) { return offsets_main(); }
