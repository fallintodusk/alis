# Makefile for Alis Project
# Quick commands for building, testing, and validating the project

# Load central UE configuration
include scripts/config/ue_env.mk

# Configuration
PROJECT_FILE := $(CURDIR)/Alis.uproject
REPORTS_DIR := $(CURDIR)/Saved/Validation/Reports
DEFAULT_MIRROR_REMOTE_URL ?= git@github.com:fallintodusk/alis.git
EFFECTIVE_MIRROR_REMOTE_URL := $(if $(strip $(MIRROR_REMOTE_URL)),$(strip $(MIRROR_REMOTE_URL)),$(DEFAULT_MIRROR_REMOTE_URL))
MIRROR_DEVELOPER_ARGS := $(if $(MIRROR_DEVELOPER_RELEASE_DIR),--developer-release-dir "$(MIRROR_DEVELOPER_RELEASE_DIR)" )$(if $(MIRROR_DEVELOPER_VERSION),--developer-version "$(MIRROR_DEVELOPER_VERSION)" )$(if $(MIRROR_DEVELOPER_PART_SIZE_MIB),--developer-part-size-mib "$(MIRROR_DEVELOPER_PART_SIZE_MIB)" )

# Detect WSL to handle Windows tool invocation and path conversion
# Environment detection
UNAME_S :=
UNAME_R :=
IS_WSL := 0

ifeq ($(OS),Windows_NT)
  # Native Windows make.exe path: keep defaults and avoid POSIX-only probes.
else
  UNAME_S := $(shell uname -s 2>/dev/null)
  UNAME_R := $(shell uname -r 2>/dev/null)
  ifeq ($(UNAME_S),Linux)
    ifneq (,$(findstring microsoft,$(shell cat /proc/version 2>/dev/null | tr '[:upper:]' '[:lower:]')))
      IS_WSL := 1
    endif
  endif
endif

# Allow manual override: FORCE_WSL=0/1
ifneq ($(FORCE_WSL),)
  IS_WSL := $(FORCE_WSL)
endif

.PHONY: help check check-uht check-syntax check-blueprints check-assets check-config check-refs check-primary-assets check-generated-json full-build clean generate generate-json open test test-all test-unit test-integration test-quick test-package prepare-tests merge-ai mirror build-module build-editor build-game build-server package release publish cinematics cinematics-convert

# Exact positional UX: `make release 2.0.0`. Only the one version goal is
# synthesized; there is no catch-all target that could hide a misspelling.
ifeq (release,$(firstword $(MAKECMDGOALS)))
  RELEASE_VERSION_GOALS := $(filter-out release,$(MAKECMDGOALS))
  ifneq ($(words $(RELEASE_VERSION_GOALS)),1)
    $(error Usage: make release X.Y.Z [RELEASE_SIGN=0] [IGNORE_LOCAL_CHANGES=1] [SOURCE_COMMIT=<40-digit-commit>] [TARGET=game])
  endif
  RELEASE_VERSION := $(firstword $(RELEASE_VERSION_GOALS))
  $(eval $(RELEASE_VERSION):;@:)
endif

RELEASE_SIGN ?= 1
IGNORE_LOCAL_CHANGES ?= 0
RELEASE_ACCEPT_INCONCLUSIVE_PERFORMANCE ?= 0
ifneq ($(IGNORE_LOCAL_CHANGES),0)
  ifneq ($(IGNORE_LOCAL_CHANGES),1)
    $(error IGNORE_LOCAL_CHANGES must be 0 or 1)
  endif
endif
ifneq ($(RELEASE_ACCEPT_INCONCLUSIVE_PERFORMANCE),0)
  ifneq ($(RELEASE_ACCEPT_INCONCLUSIVE_PERFORMANCE),1)
    $(error RELEASE_ACCEPT_INCONCLUSIVE_PERFORMANCE must be 0 or 1)
  endif
endif
ifneq ($(RELEASE_SIGN),0)
  ifneq ($(RELEASE_SIGN),1)
    $(error RELEASE_SIGN must be 0 or 1)
  endif
endif

# Exact destination dispatch for `make publish itch`.
ifeq (publish,$(firstword $(MAKECMDGOALS)))
  PUBLISH_DESTINATION_GOALS := $(filter-out publish,$(MAKECMDGOALS))
  ifneq ($(words $(PUBLISH_DESTINATION_GOALS)),1)
    $(error Usage: make publish itch [PUBLISH_VERSION=X.Y.Z] [ITCH_TARGET=user/game])
  endif
  PUBLISH_DESTINATION := $(firstword $(PUBLISH_DESTINATION_GOALS))
  $(eval $(PUBLISH_DESTINATION):;@:)
endif

ITCH_CHANNEL ?= windows
ITCH_TARGET ?= fallalis/fallalis

# Subcommand dispatch for `make cinematics <subcmd>`.
# When `cinematics` is the first goal, every following word becomes a no-op
# target so make does not error on "convert" (or future subcommands). The real
# work is done inside the `cinematics:` recipe based on CINEMATICS_ARGS.
ifeq (cinematics,$(firstword $(MAKECMDGOALS)))
  CINEMATICS_ARGS := $(filter-out cinematics,$(MAKECMDGOALS))
  ifneq ($(CINEMATICS_ARGS),)
    $(eval $(CINEMATICS_ARGS):;@:)
  endif
endif

# Exact modifier UX: `make mirror force` is `make mirror MIRROR_FORCE=1`. Only
# that one word is synthesized, so a misspelled modifier still fails.
ifeq (mirror,$(firstword $(MAKECMDGOALS)))
  ifneq ($(filter force,$(MAKECMDGOALS)),)
    MIRROR_FORCE := 1
    $(eval force:;@:)
  endif
endif

# Default target
help:
	@echo "Alis Project - Available Commands:"
	@echo ""
	@echo "  Fast Checks (no full build):"
	@echo "    make check             - Run all fast checks (UHT + BP + assets + config)"
	@echo "    make check-uht         - Validate C++ reflection markup only"
	@echo "    make check-syntax      - Validate build without compiling"
	@echo "    make check-blueprints  - Compile all Blueprints"
	@echo "    make check-assets      - Run data validation on assets"
	@echo "    make check-config      - Validate shipping ini settings (no editor)"
	@echo "    make check-refs        - Validate null materials/soft refs (needs editor)"
	@echo "    make check-primary-assets - Verify primary asset classes exist (needs editor)"
	@echo "    make check-generated-json - Verify generated definition authority (no editor)"
	@echo ""
	@echo "  Testing Commands:"
	@echo "    make test              - Run all tests (unit + integration)"
	@echo "    make test-unit         - Run unit tests only (Tier 1: plugin-internal)"
	@echo "    make test-integration  - Run integration tests only (Tier 2: cross-plugin)"
	@echo "    make test-integration-batch - Run ProjectIntegrationTests (Windows headless)"
	@echo "    make test-quick        - Run quick smoke tests"
	@echo "    make test-package EXE=<path> - Run packaged build hitch smoke test"
	@echo "    make prepare-tests     - Prepare plugins and generate code before tests"
	@echo "    make publish itch      - Publish a signed local game release to itch.io"
	@echo "    make test-unit-smart BASE=origin/main - Run selective tests against a base ref"
	@echo ""
	@echo "  Build Commands:"
	@echo "    make generate          - Generate Visual Studio project files"
	@echo "    make generate-json     - Regenerate definitions and refresh all authority manifests"
	@echo "    make full-build        - Full project build (Editor + Game)"
	@echo "    make build-editor      - Build editor only"
	@echo "    make build-module MODULE=<name> - Build specific module (fast iteration)"
	@echo "    make build-game        - Build game (standalone)"
	@echo "    make build-server      - Build dedicated server"
	@echo "    make package           - Package Shipping build and archive (no signing)"
	@echo "    make release 2.0.0     - Prepare/approve/sign/verify the exact accepted release"
	@echo "    make release 2.0.0 RELEASE_SIGN=0 - Prepare and verify without private-key access"
	@echo "    make release 2.0.0 TARGET=game - Sign and verify only the retained game"
	@echo ""
	@echo "  Utilities:"
	@echo "    make open              - Open project in Unreal Editor"
	@echo "    make clean             - Clean build artifacts"
	@echo ""
	@echo "  Cinematics:"
	@echo "    make cinematics convert - Batch ProRes .mov -> NVENC HEVC mp4 (_enc suffix) in Saved/MovieRenders"
	@echo "    make cinematics-convert - Same, hyphenated form"
	@echo ""
	@echo "  Git Workflow:"
	@echo "    make merge-ai BRANCH=<branch> - Squash merge AI work branch (clean history)"
	@echo "    make mirror - Publish to default public mirror ($(DEFAULT_MIRROR_REMOTE_URL))"
	@echo "    make mirror RTAG=v2.0.0 - Publish reviewed main and matching release tag"
	@echo "    make mirror MIRROR_DRY_RUN=1 - Preview against default mirror baseline"
	@echo "    make mirror force - Publish the current worktree, uncommitted and untracked files included"
	@echo "    make mirror MIRROR_REMOTE_URL=<url> - Override mirror remote explicitly"
	@echo "    make mirror MIRROR_DRY_RUN=1 MIRROR_EPHEMERAL_PREVIEW=1 - One-off local preview without remote"
	@echo "    make mirror MIRROR_DEVELOPER_RELEASE_DIR=<dir> MIRROR_DEVELOPER_VERSION=<version> - Add developer payload"
	@echo ""

# Fast check suite (recommended before commits)
check:
	@echo "Running fast check suite..."
	@$(MAKE) check-config
	@$(MAKE) check-primary-assets
	@$(MAKE) check-uht
	@$(MAKE) check-blueprints
	@$(MAKE) check-assets

check-generated-json:
	@echo "Checking generated definition authority (no editor)..."
ifeq ($(IS_WSL),1)
	@python3 scripts/git/mirror/refresh_developer_asset_authority.py --repo-root . --check
else
	@powershell.exe -NoLogo -NoProfile -ExecutionPolicy Bypass -File ".\scripts\git\mirror\refresh_developer_asset_authority.ps1" -Check
endif

# Individual fast checks
check-uht:
	@echo "Validating UnrealHeaderTool (reflection markup)..."
ifeq ($(IS_WSL),1)
	@mkdir -p $(REPORTS_DIR)
	@# WSL: invoke Windows UBT via cmd.exe and convert paths
	@PROJ_WIN=$$(wslpath -w "$(PROJECT_FILE)" ); \
	LOG_WIN=$$(wslpath -w "$(REPORTS_DIR)/uht.log"); \
	UE_WIN=$$(wslpath -w "$(UE_PATH)" ); \
	CMD="\"$${UE_WIN}\\Engine\\Binaries\\DotNET\\UnrealBuildTool\\UnrealBuildTool.exe\" -Mode=UnrealHeaderTool \"-Target=AlisEditor Win64 Development -Project=$${PROJ_WIN}\" -WarningsAsErrors -FailIfGeneratedCodeChanges > $${LOG_WIN} 2>&1"; \
	echo Running: cmd.exe /C $$CMD; \
	cmd.exe /C $$CMD || exit $$?; \
	if grep -Eqi "(error|exception|fail)" "$(REPORTS_DIR)/uht.log"; then \
		echo "UHT validation reported errors"; \
		exit 1; \
	else \
		echo "✓ UHT validation passed"; \
	fi
else
	@powershell -NoLogo -NoProfile -Command "if (-not (Test-Path \"$(REPORTS_DIR)\")) { New-Item -ItemType Directory -Path \"$(REPORTS_DIR)\" | Out-Null }"
	@"$(UE_PATH)/Engine/Binaries/DotNET/UnrealBuildTool/UnrealBuildTool.exe" \
		-Mode=UnrealHeaderTool \
		"-Target=AlisEditor Win64 Development -Project=\"$(PROJECT_FILE)\"" \
		-WarningsAsErrors \
		-FailIfGeneratedCodeChanges \
		> "$(REPORTS_DIR)/uht.log" 2>&1
	@echo "✓ UHT validation passed"
endif

check-syntax:
	@echo "Validating build syntax (no compile)..."
ifeq ($(IS_WSL),1)
	@mkdir -p $(REPORTS_DIR)
	@PROJ_WIN=$$(wslpath -w "$(PROJECT_FILE)"); \
	LOG_WIN=$$(wslpath -w "$(REPORTS_DIR)/skipcompile.log"); \
	UE_WIN=$$(wslpath -w "$(UE_PATH)"); \
	CMD="\"$${UE_WIN}\\Engine\\Build\\BatchFiles\\Build.bat\" AlisEditor Win64 Development \"$${PROJ_WIN}\" -skipcompile -NoHotReload > $${LOG_WIN} 2>&1"; \
	echo Running: cmd.exe /C $$CMD; \
	cmd.exe /C $$CMD || exit $$?; \
	echo "✓ Syntax validation passed"
else
	@powershell -NoLogo -NoProfile -Command "if (-not (Test-Path \"$(REPORTS_DIR)\")) { New-Item -ItemType Directory -Path \"$(REPORTS_DIR)\" | Out-Null }"
	@"$(UE_PATH)/Engine/Build/BatchFiles/Build.bat" \
		AlisEditor Win64 Development \
		"$(PROJECT_FILE)" \
		-skipcompile \
		-NoHotReload \
		> "$(REPORTS_DIR)/skipcompile.log" 2>&1
	@echo "✓ Syntax validation passed"
endif

check-blueprints:
	@echo "Compiling all Blueprints..."
ifeq ($(IS_WSL),1)
	@mkdir -p $(REPORTS_DIR)
	@echo "WSL detected: skipping direct blueprint compile; run from PowerShell:" \
		&& echo "  \"$(UE_PATH)\\Engine\\Binaries\\Win64\\UnrealEditor-Cmd.exe\" \"$$(wslpath -w "$(PROJECT_FILE)")\" -run=CompileAllBlueprints -unattended -nop4 -CrashForUAT -log=\"$$(wslpath -w "$(REPORTS_DIR)/bp_compile.log")\"" \
		&& echo "(Log will be saved to $(REPORTS_DIR)/bp_compile.log)" \
		&& echo "✓ Skipped in WSL"
else
	@powershell -NoLogo -NoProfile -Command "if (-not (Test-Path \"$(REPORTS_DIR)\")) { New-Item -ItemType Directory -Path \"$(REPORTS_DIR)\" | Out-Null }"
	@"$(UE_PATH)/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" \
		"$(PROJECT_FILE)" \
		-run=CompileAllBlueprints \
		-unattended \
		-nop4 \
		-CrashForUAT \
		-log="$(REPORTS_DIR)/bp_compile.log"
	@echo "✓ All Blueprints compiled"
endif

check-assets:
	@echo "Running data validation..."
ifeq ($(IS_WSL),1)
	@mkdir -p $(REPORTS_DIR)
	@echo "WSL detected: skipping direct data validation; run from PowerShell:" \
		&& echo "  \"$(UE_PATH)\\Engine\\Binaries\\Win64\\UnrealEditor-Cmd.exe\" \"$$(wslpath -w "$(PROJECT_FILE)")\" -run=DataValidation -unattended -nop4 -log=\"$$(wslpath -w "$(REPORTS_DIR)/data_validation.log")\"" \
		&& echo "(Log will be saved to $(REPORTS_DIR)/data_validation.log)" \
		&& echo "✓ Skipped in WSL"
else
	@cmd /C "if not exist \"$(REPORTS_DIR_WIN)\" mkdir \"$(REPORTS_DIR_WIN)\""
	@"$(UE_PATH)/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" \
		"$(PROJECT_FILE)" \
		-run=DataValidation \
		-unattended \
		-nop4 \
		-log="$(REPORTS_DIR)/data_validation.log"
	@echo "✓ Data validation complete"
endif

# Shipping ini validation (pure Python, no editor, <1s)
check-config:
	@echo "Validating shipping ini settings..."
	@python scripts/ue/check/config/validate_shipping_ini.py

# Null material / soft reference validation (needs editor)
check-refs:
	@echo "Validating soft references and null materials..."
	@cmd /C "scripts\\ue\\check\\assets\\validate_soft_refs.bat"

# Primary asset directory presence (pure Python, no editor, <1s)
check-primary-assets:
	@echo "Verifying primary asset directories..."
	@python scripts/ue/check/assets/check_primary_assets.py

# Packaged build hitch smoke test (needs packaged exe)
# Usage: make test-package EXE=C:\builds\Alis\Alis.exe
test-package:
ifndef EXE
	@echo "ERROR: EXE parameter required"
	@echo "Usage: make test-package EXE=<path-to-packaged-Alis.exe>"
	@exit 1
endif
	@echo "Running packaged build hitch smoke test..."
	@powershell.exe -NoLogo -NoProfile -ExecutionPolicy Bypass \
		-File "scripts/ue/test/smoke/packaged_boot_test.ps1" \
		-ExePath "$(EXE)"

# Generate project files
generate:
	@echo "Generating Visual Studio project files..."
ifeq ($(IS_WSL),1)
	@PROJ_WIN=$$(wslpath -w "$(PROJECT_FILE)"); \
	UE_WIN=$$(wslpath -w "$(UE_PATH)"); \
	CMD="\"$${UE_WIN}\\Engine\\Build\\BatchFiles\\Build.bat\" -projectfiles -project=\"$${PROJ_WIN}\" -game -engine"; \
	echo Running: cmd.exe /C $$CMD; \
	cmd.exe /C $$CMD || exit $$?; \
	echo "✓ Project files generated"
else
	@"$(UE_PATH)/Engine/Build/BatchFiles/Build.bat" \
		-projectfiles \
		-project="$(PROJECT_FILE)" \
		-game \
		-engine
	@echo "✓ Project files generated"
endif

generate-json:
	@echo "Regenerating generated definitions and refreshing all authority manifests..."
ifeq ($(IS_WSL),1)
	@command -v powershell.exe >/dev/null 2>&1 || { echo "[ERROR] make generate-json requires Windows PowerShell and the installed Unreal Editor; WSL interop is unavailable."; exit 2; }
	@powershell.exe -NoLogo -NoProfile -ExecutionPolicy Bypass -File "$$(wslpath -w "$(CURDIR)/scripts/git/mirror/refresh_developer_asset_authority.ps1")" -Regenerate
else
	@powershell.exe -NoLogo -NoProfile -ExecutionPolicy Bypass -File ".\\scripts\\git\\mirror\\refresh_developer_asset_authority.ps1" -Regenerate
endif

# Full builds
full-build: build-editor build-game

build-editor:
	@echo "Building Alis Editor..."
ifeq ($(IS_WSL),1)
	@PROJ_WIN=$$(wslpath -w "$(PROJECT_FILE)"); \
	UE_WIN=$$(wslpath -w "$(UE_PATH)"); \
	CMD="\"$${UE_WIN}\\Engine\\Build\\BatchFiles\\Build.bat\" AlisEditor Win64 Development \"$${PROJ_WIN}\""; \
	echo Running: cmd.exe /C $$CMD; \
	cmd.exe /C $$CMD || exit $$?; \
	echo "✓ Editor build complete"
else
	@"$(UE_PATH)/Engine/Build/BatchFiles/Build.bat" \
		AlisEditor Win64 Development \
		"$(PROJECT_FILE)"
	@echo "✓ Editor build complete"
endif

# NOTE: WSL users should call scripts/ue/build/ directly or use cmd.exe wrapper
# Build specific module (fast iteration)
# Usage: make build-module MODULE=ProjectContentPacks
build-module:
ifndef MODULE
	@echo "ERROR: MODULE parameter required"
	@echo "Usage: make build-module MODULE=<ModuleName>"
	@echo "Example: make build-module MODULE=ProjectContentPacks"
	@exit 1
endif
	@echo "Building module: $(MODULE)..."
ifeq ($(IS_WSL),1)
	@PROJ_WIN=$$(wslpath -w "$(PROJECT_FILE)"); \
	UE_WIN=$$(wslpath -w "$(UE_PATH)"); \
	CMD="\"$${UE_WIN}\\Engine\\Build\\BatchFiles\\Build.bat\" AlisEditor Win64 Development \"$${PROJ_WIN}\" -WaitMutex -Module=$(MODULE)"; \
	echo Running: cmd.exe /C $$CMD; \
	cmd.exe /C $$CMD || exit $$?; \
	echo "✓ Module $(MODULE) build complete"
else
	@"$(UE_PATH)/Engine/Build/BatchFiles/Build.bat" \
		AlisEditor Win64 Development \
		"$(PROJECT_FILE)" \
		-WaitMutex \
		-Module=$(MODULE)
	@echo "✓ Module $(MODULE) build complete"
endif

build-game:
	@echo "Building Alis Game (standalone)..."
ifeq ($(IS_WSL),1)
	@PROJ_WIN=$$(wslpath -w "$(PROJECT_FILE)"); \
	UE_WIN=$$(wslpath -w "$(UE_PATH)"); \
	CMD="\"$${UE_WIN}\\Engine\\Build\\BatchFiles\\Build.bat\" Alis Win64 Development \"$${PROJ_WIN}\""; \
	echo Running: cmd.exe /C $$CMD; \
	cmd.exe /C $$CMD || exit $$?; \
	echo "✓ Game build complete"
else
	@"$(UE_PATH)/Engine/Build/BatchFiles/Build.bat" \
		Alis Win64 Development \
		"$(PROJECT_FILE)"
	@echo "✓ Game build complete"
endif

build-server:
	@echo "Building Alis Dedicated Server..."
ifeq ($(IS_WSL),1)
	@PROJ_WIN=$$(wslpath -w "$(PROJECT_FILE)"); \
	UE_WIN=$$(wslpath -w "$(UE_PATH)"); \
	CMD="\"$${UE_WIN}\\Engine\\Build\\BatchFiles\\Build.bat\" AlisServer Win64 Development \"$${PROJ_WIN}\""; \
	echo Running: cmd.exe /C $$CMD; \
	cmd.exe /C $$CMD || exit $$?; \
	echo "✓ Server build complete"
else
	@"$(UE_PATH)/Engine/Build/BatchFiles/Build.bat" \
		AlisServer Win64 Development \
		"$(PROJECT_FILE)"
	@echo "✓ Server build complete"
endif

# Open editor
open:
	@echo "Opening Unreal Editor..."
ifeq ($(IS_WSL),1)
	@PROJ_WIN=$$(wslpath -w "$(PROJECT_FILE)"); \
	UE_WIN=$$(wslpath -w "$(UE_PATH)"); \
	CMD="\"$${UE_WIN}\\Engine\\Binaries\\Win64\\UnrealEditor.exe\" \"$${PROJ_WIN}\""; \
	echo Running: cmd.exe /C $$CMD; \
	cmd.exe /C $$CMD
else
	@"$(UE_PATH)/Engine/Binaries/Win64/UnrealEditor.exe" "$(PROJECT_FILE)"
endif

# Clean
clean:
	@echo "Cleaning build artifacts..."
	@rm -rf Binaries/ Intermediate/ Saved/
	@rm -rf Plugins/*/Binaries/ Plugins/*/Intermediate/
	@rm -rf Saved/Validation/Reports/
	@echo "✓ Clean complete"

# Testing targets
prepare-tests:
	@echo "Preparing plugins for testing..."
	@bash scripts/ue/test/lib/prepare_tests.sh

test: prepare-tests
	@echo "Running all tests..."
	@bash scripts/ue/test/unit/run_tests.sh --all

test-unit: prepare-tests
	@echo "Running unit tests (Tier 1: plugin-internal)..."
	@bash scripts/ue/test/unit/run_tests.sh --unit

test-integration: prepare-tests
	@echo "Running integration tests (Tier 2: cross-plugin)..."
	@bash scripts/ue/test/unit/run_tests.sh --integration

test-quick: prepare-tests
	@echo "Running quick smoke tests..."
	@bash scripts/ue/test/unit/run_tests.sh --quick

test-unit-smart:
	@echo "Running selective unit tests (changed plugins only)..."
	@bash scripts/ue/test/unit/selective.sh $(if $(BASE),--base "$(BASE)")

# Windows-specific integration test target (uses shell script)
test-integration-batch:
	@echo "Running ProjectIntegrationTests (headless script)..."
	@bash scripts/ue/test/integration/integration.sh

# Git workflow automation
merge-ai:
	@bash scripts/git/squash_merge.sh $(BRANCH)

# Bare mirror is always generic. RTAG is the only switch into reviewed release
# publication; pending release folders never change dispatch.
mirror:
ifeq ($(IS_WSL),1)
	@set -eu; \
	if [ -n "$(strip $(RTAG))" ]; then echo "[ERROR] RTAG release publication requires native Windows PowerShell/Make."; exit 2; fi; \
	echo "[INFO] mirror mode: generic"; \
	CMD="./scripts/git/mirror/mirror_to_github.sh"; \
	set --; \
	if [ -n "$(MIRROR_REMOTE_URL)" ]; then set -- "$$@" --remote-url "$(MIRROR_REMOTE_URL)"; fi; \
	if [ -n "$(MIRROR_BRANCH)" ]; then set -- "$$@" --branch "$(MIRROR_BRANCH)"; fi; \
	if [ -n "$(MIRROR_EXCLUDE_FILE)" ]; then set -- "$$@" --exclude-file "$(MIRROR_EXCLUDE_FILE)"; fi; \
	if [ -n "$(MIRROR_FORBIDDEN_PATTERNS_FILE)" ]; then set -- "$$@" --forbidden-patterns-file "$(MIRROR_FORBIDDEN_PATTERNS_FILE)"; fi; \
	if [ -n "$(MIRROR_DEVELOPER_RELEASE_DIR)" ]; then set -- "$$@" --developer-release-dir "$(MIRROR_DEVELOPER_RELEASE_DIR)"; fi; \
	if [ -n "$(MIRROR_DEVELOPER_VERSION)" ]; then set -- "$$@" --developer-version "$(MIRROR_DEVELOPER_VERSION)"; fi; \
	if [ -n "$(MIRROR_DEVELOPER_PART_SIZE_MIB)" ]; then set -- "$$@" --developer-part-size-mib "$(MIRROR_DEVELOPER_PART_SIZE_MIB)"; fi; \
	if [ "$(MIRROR_DRY_RUN)" = "1" ]; then \
		set -- "$$@" --dry-run; \
	else \
		set -- "$$@" --push; \
	fi; \
	if [ "$(MIRROR_EPHEMERAL_PREVIEW)" = "1" ]; then set -- "$$@" --ephemeral-preview; fi; \
	if [ "$(MIRROR_FORCE)" = "1" ]; then set -- "$$@" --force; fi; \
	if [ -n "$(MIRROR_ARGS)" ]; then set -- "$$@" $(MIRROR_ARGS); fi; \
	echo "[INFO] mirror args: $$*"; \
	if [ -n "$(MIRROR_GIT_SSH_COMMAND)" ]; then \
		MIRROR_GIT_SSH_COMMAND="$(MIRROR_GIT_SSH_COMMAND)" bash "$$CMD" "$$@"; \
	else \
		bash "$$CMD" "$$@"; \
	fi
else
	@echo [INFO] mirror target uses PowerShell wrapper on Windows
	@echo [INFO] mirror remote: $(EFFECTIVE_MIRROR_REMOTE_URL)
ifneq ($(strip $(RTAG)),)
ifeq ($(strip $(MIRROR_BRANCH)$(MIRROR_EXCLUDE_FILE)$(MIRROR_FORBIDDEN_PATTERNS_FILE)$(MIRROR_DEVELOPER_RELEASE_DIR)$(MIRROR_DEVELOPER_VERSION)$(MIRROR_DEVELOPER_PART_SIZE_MIB)$(MIRROR_DRY_RUN)$(MIRROR_EPHEMERAL_PREVIEW)$(MIRROR_FORCE)$(MIRROR_ARGS)),)
	@echo [INFO] mirror mode: reviewed release publication
	@powershell.exe -NoLogo -NoProfile -ExecutionPolicy Bypass -File ".\scripts\git\mirror\publish_reviewed_release_source.ps1" -RemoteUrl "$(EFFECTIVE_MIRROR_REMOTE_URL)" $(if $(strip $(RTAG)),-ReleaseTag "$(strip $(RTAG))")
else
	@echo [ERROR] RTAG cannot be combined with generic MIRROR_* publication arguments.
	@exit 2
endif
else
	@echo [INFO] mirror mode: generic
	@echo [INFO] mirror args: --remote-url "$(EFFECTIVE_MIRROR_REMOTE_URL)" $(if $(MIRROR_BRANCH),--branch "$(MIRROR_BRANCH)" )$(if $(MIRROR_EXCLUDE_FILE),--exclude-file "$(MIRROR_EXCLUDE_FILE)" )$(if $(MIRROR_FORBIDDEN_PATTERNS_FILE),--forbidden-patterns-file "$(MIRROR_FORBIDDEN_PATTERNS_FILE)" )$(MIRROR_DEVELOPER_ARGS)$(if $(filter 1,$(MIRROR_DRY_RUN)),--dry-run,--push) $(if $(filter 1,$(MIRROR_EPHEMERAL_PREVIEW)),--ephemeral-preview )$(if $(filter 1,$(MIRROR_FORCE)),--force )$(MIRROR_ARGS)
	@$(if $(MIRROR_GIT_SSH_COMMAND),set "MIRROR_GIT_SSH_COMMAND=$(MIRROR_GIT_SSH_COMMAND)" && )powershell.exe -NoLogo -NoProfile -ExecutionPolicy Bypass -File ".\\scripts\\git\\mirror\\mirror_to_github.ps1" --remote-url "$(EFFECTIVE_MIRROR_REMOTE_URL)" $(if $(MIRROR_BRANCH),--branch "$(MIRROR_BRANCH)" )$(if $(MIRROR_EXCLUDE_FILE),--exclude-file "$(MIRROR_EXCLUDE_FILE)" )$(if $(MIRROR_FORBIDDEN_PATTERNS_FILE),--forbidden-patterns-file "$(MIRROR_FORBIDDEN_PATTERNS_FILE)" )$(MIRROR_DEVELOPER_ARGS)$(if $(filter 1,$(MIRROR_DRY_RUN)),--dry-run,--push) $(if $(filter 1,$(MIRROR_EPHEMERAL_PREVIEW)),--ephemeral-preview )$(if $(filter 1,$(MIRROR_FORCE)),--force )$(MIRROR_ARGS)
endif
endif

# Source engine path comes from scripts/config/ue_path.conf via ue_env.mk
# (UE_SOURCE_PATH key). No default here - SOT only. The guard below fails
# ONLY this target, never unrelated make commands.

# Package Shipping build with source engine + release archive.
# Cross-owner release approval and signing are separate fail-closed steps.
package:
	@$(if $(strip $(UE_SOURCE_PATH)),,$(error UE_SOURCE_PATH not set - declare it in scripts/config/ue_path.conf (source-release packaging requires an explicit source engine root)))
	@echo "Packaging Shipping build (source engine release archive)..."
	@powershell.exe -NoLogo -NoProfile -ExecutionPolicy Bypass \
		-File "scripts/ue/package/package_release.ps1" \
		-EngineRoot "$(UE_SOURCE_PATH)" \
		-CreateReleaseArchive

# Prepare, checkpoint, and finalize all local release inputs for one version.
# This target never writes to GitHub; it resumes safely at human-only gates.
release:
ifeq ($(IGNORE_LOCAL_CHANGES),1)
	@$(if $(filter 0,$(RELEASE_SIGN)),,$(error IGNORE_LOCAL_CHANGES=1 requires RELEASE_SIGN=0))
	@$(if $(strip $(TARGET)),$(error IGNORE_LOCAL_CHANGES=1 does not support TARGET),)
	@powershell.exe -NoLogo -NoProfile -ExecutionPolicy Bypass \
		-File "scripts/ue/package/check_committed_release.ps1" \
		-ReleaseVersion "$(RELEASE_VERSION)" -AllowRejectedDevelopmentPreview $(if $(filter 1,$(RELEASE_ACCEPT_INCONCLUSIVE_PERFORMANCE)),-AcceptInconclusivePerformance,) $(if $(strip $(SOURCE_COMMIT)),-SourceCommit "$(strip $(SOURCE_COMMIT))",)
else
	@powershell.exe -NoLogo -NoProfile -ExecutionPolicy Bypass \
		-File "scripts/ue/package/release.ps1" \
		-ReleaseVersion "$(RELEASE_VERSION)" $(if $(strip $(TARGET)),-Target "$(strip $(TARGET))",) $(if $(filter 0,$(RELEASE_SIGN)),-SkipSigning,) $(if $(filter 1,$(RELEASE_ACCEPT_INCONCLUSIVE_PERFORMANCE)),-AcceptInconclusivePerformance,) $(if $(strip $(SOURCE_COMMIT)),-SourceCommit "$(strip $(SOURCE_COMMIT))",)
endif

# Publish an already signed local release. This target never builds or signs.
publish:
ifeq ($(PUBLISH_DESTINATION),itch)
	@powershell.exe -NoLogo -NoProfile -ExecutionPolicy Bypass \
		-File "scripts/ue/package/publish_itch.ps1" \
		-Target "$(strip $(ITCH_TARGET))" \
		-Channel "$(strip $(ITCH_CHANNEL))" \
		$(if $(strip $(PUBLISH_VERSION)),-ReleaseVersion "$(strip $(PUBLISH_VERSION))",) \
		$(if $(strip $(BUTLER_PATH)),-ButlerPath "$(strip $(BUTLER_PATH))",)
else
	@echo "Unknown publish destination: $(PUBLISH_DESTINATION)"
	@echo "Available: itch"
	@exit 2
endif

# Cinematics: batch ProRes .mov -> NVENC HEVC mp4
cinematics-convert:
	@powershell.exe -NoLogo -NoProfile -ExecutionPolicy Bypass \
		-File "scripts/ue/cinematic/convert.ps1"

# Subcommand entrypoint: `make cinematics convert`
cinematics:
ifeq ($(CINEMATICS_ARGS),convert)
	@powershell.exe -NoLogo -NoProfile -ExecutionPolicy Bypass \
		-File "scripts/ue/cinematic/convert.ps1"
else ifeq ($(CINEMATICS_ARGS),)
	@echo "Usage: make cinematics <subcommand>"
	@echo "  convert    Batch ProRes .mov -> NVENC HEVC mp4 (_enc suffix)"
	@exit 1
else
	@echo "Unknown subcommand: $(CINEMATICS_ARGS)"
	@echo "Available: convert"
	@exit 1
endif
