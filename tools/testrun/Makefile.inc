# Host tools under tools/ (system cc). Included from the top-level Makefile.
# Binaries land in $(BUILDDIR)/tools/.

TOOLSBUILD := $(BUILDDIR)/tools
HOSTTOOL_CFLAGS := -std=c99 -pedantic -Wall -Wextra -O2 -D_POSIX_C_SOURCE=200809L -D_DEFAULT_SOURCE
TESTRUN_UTIL := $(TOOLSBUILD)/testrun_util.o
TESTRUN_DIR := tools/testrun

GEN_ARCHITECTURES := $(TOOLSBUILD)/gen_architectures
CHECK_SIX_COVERAGE := $(TOOLSBUILD)/check_six_coverage
COMPARE_CODEGEN := $(TOOLSBUILD)/compare_codegen
CHECK_COMPILER_ARCHITECTURE := $(TOOLSBUILD)/check_compiler_architecture

TESTRUN_BINS := \
	$(TOOLSBUILD)/run_native_tests \
	$(TOOLSBUILD)/run_native_diag_tests \
	$(TOOLSBUILD)/run_target_print_tests \
	$(TOOLSBUILD)/run_target_matrix \
	$(TOOLSBUILD)/run_sysroot_tests \
	$(TOOLSBUILD)/run_install_filter_tests \
	$(TOOLSBUILD)/run_size_gates \
	$(TOOLSBUILD)/run_data_model_tests \
	$(TOOLSBUILD)/run_ir_tests \
	$(TOOLSBUILD)/run_object_tests \
	$(TOOLSBUILD)/run_link_tests \
	$(TOOLSBUILD)/run_elf_input_tests \
	$(TOOLSBUILD)/run_bare_tests \
	$(TOOLSBUILD)/run_cpu_tests \
	$(TOOLSBUILD)/run_tab2c_tests \
	$(TOOLSBUILD)/run_z80_native_tests \
	$(TOOLSBUILD)/run_riscv64_native_tests \
	$(TOOLSBUILD)/run_alef_libc_test \
	$(TOOLSBUILD)/run_c99_tests \
	$(TOOLSBUILD)/run_libm_test \
	$(TOOLSBUILD)/run_libposix_test \
	$(TOOLSBUILD)/run_libc_asm_tests \
	$(TOOLSBUILD)/run_asm_tests \
	$(TOOLSBUILD)/run_switch_lowering_test \
	$(TOOLSBUILD)/run_native_samples \
	$(TOOLSBUILD)/run_pipeline_parity \
	$(TOOLSBUILD)/run_samples_tests \
	$(TOOLSBUILD)/run_stress_tests \
	$(TOOLSBUILD)/run_unit_tests \
	$(TOOLSBUILD)/run_fuzz \
	$(TOOLSBUILD)/run_soak \
	$(TOOLSBUILD)/run_driver_tests \
	$(TOOLSBUILD)/measure_process_overhead

$(TOOLSBUILD)/.dir:
	mkdir -p $(TOOLSBUILD)
	@touch $@

$(GEN_ARCHITECTURES): tools/gen_architectures/gen_architectures.c | $(TOOLSBUILD)/.dir
	$(CC) $(HOSTTOOL_CFLAGS) -o $@ $<

$(CHECK_SIX_COVERAGE): tools/check_six_coverage/check_six_coverage.c | $(TOOLSBUILD)/.dir
	$(CC) $(HOSTTOOL_CFLAGS) -o $@ $<

$(CHECK_COMPILER_ARCHITECTURE): tools/check_compiler_architecture/check_compiler_architecture.c | $(TOOLSBUILD)/.dir
	$(CC) $(HOSTTOOL_CFLAGS) -o $@ $<

# Not used by any test: a measuring aid (`make compare-codegen`).
$(COMPARE_CODEGEN): tools/compare_codegen/compare_codegen.c | $(TOOLSBUILD)/.dir
	$(CC) $(HOSTTOOL_CFLAGS) -o $@ $<

$(TESTRUN_UTIL): $(TESTRUN_DIR)/util.c $(TESTRUN_DIR)/util.h | $(TOOLSBUILD)/.dir
	$(CC) $(HOSTTOOL_CFLAGS) -c -o $@ $(TESTRUN_DIR)/util.c

define TESTRUN_LINK
$(TOOLSBUILD)/$(1): $(TESTRUN_DIR)/$(1).c $(TESTRUN_UTIL) $(TESTRUN_DIR)/util.h
	$$(CC) $$(HOSTTOOL_CFLAGS) -I$$(TESTRUN_DIR) -o $$@ $$(TESTRUN_DIR)/$(1).c $$(TESTRUN_UTIL)
endef

TESTRUN_SIMPLE := \
	run_native_tests run_native_diag_tests run_target_print_tests run_target_matrix \
	run_sysroot_tests run_install_filter_tests run_size_gates run_data_model_tests run_ir_tests \
	run_object_tests run_link_tests run_elf_input_tests run_bare_tests run_cpu_tests run_tab2c_tests run_z80_native_tests \
	run_riscv64_native_tests run_c99_tests run_libm_test run_libposix_test \
	run_libc_asm_tests run_asm_tests run_switch_lowering_test run_native_samples \
	run_pipeline_parity run_samples_tests run_stress_tests run_unit_tests run_fuzz run_soak measure_process_overhead run_alef_libc_test \
	run_driver_tests

$(foreach t,$(TESTRUN_SIMPLE),$(eval $(call TESTRUN_LINK,$(t))))

.PHONY: host-tools
host-tools: $(GEN_ARCHITECTURES) $(CHECK_SIX_COVERAGE) $(COMPARE_CODEGEN) $(TESTRUN_BINS)
