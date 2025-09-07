#!/bin/bash

# Get the input path of this script as called
input_path="$0"
# Remove the trailing slash if present
input_path="${input_path%/}"
# Extract the directory name
RUN_PATH_ARG="${input_path%/*}"

unset input_path ;

# Function to run a test
run_test() {
	local makefile=$1
	local target=$2
	local expected_output=$(cat <"$3" 2>&1)

	# Run NullForge with the given makefile and target
	make -f "$makefile" "$target" 2>&1 >> "$makefile.out";
	output=$(cat <"$makefile.out")
	rm -f "$makefile.out"
	# Compare the output with the expected output
	if [ "$output" == "$expected_output" ]; then
		echo "Test passed: $makefile $target";
	else
		echo "Test failed: $makefile $target";
		echo "Expected:";
		echo "$expected_output";
		echo "Got:";
		echo "$output";
	fi;
}

# Define test cases
test_cases=(
	"test_makefile1.mk all expect_makefile1.log"
	"test_makefile2.mk prog expect_makefile2.log"
)

# Run all test cases
for test_case in "${test_cases[@]}"; do
	IFS=' ' read -r makefile target expected_output <<< "$test_case"
	if [ -d "$RUN_PATH_ARG" ]; then
		run_test "$RUN_PATH_ARG"/"$makefile" "$target" "$RUN_PATH_ARG"/"$expected_output"
	else
		run_test "$makefile" "$target" "$expected_output"
	fi;
done;

unset PATH_ARG ;
