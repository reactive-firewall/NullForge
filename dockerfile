# Use the official Alpine Linux image as the base image
FROM --platform="linux/${TARGETARCH}" alpine:latest as nullforge-anvil

RUN mkdir -p /NullForge/Make && \
    mkdir -p /NullForge/tests

# Set the working directory inside the container
WORKDIR /NullForge

# Install necessary dependencies and build tools
RUN apk update && \
    apk add --no-cache \
    clang \
    llvm \
    cmd:bash

# Copy the project files into the container
COPY build-make.bash /NullForge/build-makefile.bash
COPY Make/* /NullForge/Make/
COPY tests/* /NullForge/tests/
COPY LICENSE /NullForge/LICENSE

# Build the project using the provided build script
RUN ./build-make.bash

# Make the test runner script executable
RUN chmod +x tests/test_runner.sh

# Run the tests
RUN ./tests/test_runner.sh

# Set the entry point to run the compiled binary
ENTRYPOINT ["./out/usr/bin/make"]

# Stage 2: Create the final image
# shellcheck disable=SC2154
FROM --platform="linux/${TARGETARCH}" scratch AS nullforge-make0

# set inherited values
LABEL version="1.0"
LABEL org.opencontainers.image.title="NullForge-make-0"
LABEL org.opencontainers.image.description="Empty image with stage0 make installed"
LABEL org.opencontainers.image.vendor="individual"
LABEL org.opencontainers.image.licenses="Apache-2.0"

COPY --from=nullforge-anvil /NullForge/out/usr/* /
COPY --from=nullforge-anvil /NullForge/LICENSE /LICENSE

ENTRYPOINT ["/bin/make"]
