/*
 make0.c - Nullforge

 Copyright 2025 Mr. Walls <reactive-firewall@users.noreply.github.com>

 Licensed under the Apache License, Version 2.0 (the "License");
 you may not use this file except in compliance with the License.
 You may obtain a copy of the License at

 https://github.com/reactive-firewall/Strive?tab=Apache-2.0-1-ov-file

 Unless required by applicable law or agreed to in writing, software
 distributed under the License is distributed on an "AS IS" BASIS,
 WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 See the License for the specific language governing permissions and
 limitations under the License.

 Created by Mr. Walls on 2025.08.29.
 */
/*
 *
 * Features:
 *  - Variables: NAME = value, NAME := value, NAME += value
 *  - Multiple recipe lines per rule (tab-starting)
 *  - Pattern rules with single '%' wildcard (e.g., %.o: %.c)
 *  - Built-in C compile/link implicit rules:
 *      %.o: %.c  -> $(CC) -c $(CFLAGS) -o $@ $<
 *      prog: objs... -> $(CC) $(LDFLAGS) -o $@ $^
 *  - Automatic vars: $@, $<, $^, $*, and simple $(VAR) / ${VAR}
 *
 * Limitations:
 *  - Simpler variable semantics: "=" and ":=" both expanded immediately.
 *  - Single % wildcard per pattern only.
 *  - One Makefile only, no include.
 *  - No parallel jobs, no conditionals.
 *
 * Build:
 *   ../build-make.bash
 *
 * Usage:
 *   ./make [-f Makefile] [-q] target...
 */

#include "make0.h"

static rule_t rules[MAX_RULES];
static int nrules = 0;
static var_t vars[MAX_VARS];
static int nvars = 0;
static char *makefile = "Makefile";
static int quiet = 0;

/* Utility allocs */
static void *xmalloc(size_t n) {
	void *p = malloc(n);
	if (!p) { fprintf(stderr, "out of memory\n"); exit(1); }
	return p;
}
static char *xstrdup(const char *s) {
	char *r = xmalloc(strlen(s) + 1);
	strcpy(r, s);
	return r;
}

/* Variables */
static void set_var(const char *name, const char *value, int append) {
	int i;
	for (i = 0; i < nvars; i++) {
		if (strcmp(vars[i].name, name) == 0) {
			if (append) {
				char *nv = xmalloc(strlen(vars[i].value) + strlen(value) + 2);
				sprintf(nv, "%s %s", vars[i].value, value);
				free(vars[i].value);
				vars[i].value = nv;
			} else {
				free(vars[i].value);
				vars[i].value = xstrdup(value);
			}
			return;
		}
	}
	if (nvars >= MAX_VARS) { fprintf(stderr, "too many vars\n"); exit(1); }
	vars[nvars].name = xstrdup(name);
	vars[nvars].value = xstrdup(value);
	nvars++;
}
static const char *get_var(const char *name) {
	int i;
	for (i = 0; i < nvars; i++) {
		if (strcmp(vars[i].name, name) == 0) return vars[i].value;
	}
	return NULL;
}

/* Trim */
static void trim(char *s) {
	char *a = s;
	while (*a == ' ' || *a == '\t' || *a == '\r' || *a == '\n') a++;
	if (a != s) memmove(s, a, strlen(a) + 1);
	char *e = s + strlen(s) - 1;
	while (e >= s && (*e == ' ' || *e == '\t' || *e == '\r' || *e == '\n')) { *e = 0; e--; }
}

/* Expand variables and automatic vars.
 * Supports $(VAR) and ${VAR}, and automatic $@ $< $^ $*
 */
static char *expand_vars_full(const char *in, const char *target, const char *first_dep, char **all_deps, int ndeps, const char *stem) {
	char out[MAX_LINE * 4];
	const char *p = in;
	char *q = out;
	while (*p) {
		if (*p == '$') {
			p++;
			if (*p == '@') {
				if (target) { strcpy(q, target); q += strlen(target); }
				p++;
			} else if (*p == '<') {
				if (first_dep) { strcpy(q, first_dep); q += strlen(first_dep); }
				p++;
			} else if (*p == '^') {
				/* all deps joined by space */
				int i;
				for (i = 0; i < ndeps; i++) {
					if (i) { *q++ = ' '; }
					strcpy(q, all_deps[i]); q += strlen(all_deps[i]);
				}
				p++;
			} else if (*p == '*') {
				if (stem) { strcpy(q, stem); q += strlen(stem); }
				p++;
			} else if (*p == '(' || *p == '{') {
				char term = (*p == '(') ? ')' : '}';
				p++;
				const char *start = p;
				while (*p && *p != term) p++;
				int len = p - start;
				char name[128];
				if (len <= 0 || len >= (int)sizeof(name)) { if (*p == term) p++; continue; }
				memcpy(name, start, len); name[len] = 0;
				const char *val = get_var(name);
				if (val) { strcpy(q, val); q += strlen(val); }
				if (*p == term) p++;
			} else {
				/* unknown, copy literal */
				*q++ = '$';
			}
		} else {
			*q++ = *p++;
		}
	}
	*q = 0;
	return xstrdup(out);
}

/* File mtime */
static int file_mtime(const char *path, time_t *out) {
	struct stat st;
	if (stat(path, &st) != 0) return -1;
	*out = st.st_mtime;
	return 0;
}

/* Rule helpers */
static rule_t *find_rule(const char *target) {
	int i;
	for (i = 0; i < nrules; i++) {
		if (rules[i].target && strcmp(rules[i].target, target) == 0) return &rules[i];
	}
	return NULL;
}

/* Find pattern rule matching target; supports one '%' only.
 * Returns rule pointer and sets stem_out (caller must free) */
static rule_t *find_pattern_rule(const char *target, char **stem_out) {
	int i;
	for (i = 0; i < nrules; i++) {
		if (!rules[i].pattern) continue;
		char *pat = rules[i].pattern;
		char *pct = strchr(pat, '%');
		if (!pct) continue;
		int pre = pct - pat;
		int suf = strlen(pat) - pre - 1;
		int tlen = strlen(target);
		if (tlen < pre + suf) continue;
		if (strncmp(pat, target, pre) != 0) continue;
		if (suf > 0) {
			if (strncmp(pat + pre + 1, target + tlen - suf, suf) != 0) continue;
		}
		int stemlen = tlen - pre - suf;
		char *stem = xmalloc(stemlen + 1);
		memcpy(stem, target + pre, stemlen);
		stem[stemlen] = 0;
		*stem_out = stem;
		return &rules[i];
	}
	return NULL;
}

static int is_phony(rule_t *r) { return r->phony; }

/**
 * expand_dep - Expand a single dependency pattern containing a single '%'.
 *
 * Signature:
 *   char *expand_dep(const char *dep_pattern, const char *stem)
 *
 * Description:
 *   If dep_pattern contains a '%' and stem is non-NULL, returns a newly
 *   allocated string where the first '%' is replaced by stem. If no '%'
 *   is present or stem is NULL, returns a strdup of dep_pattern.
 *
 *   The caller is responsible for freeing the returned string.
 *
 * Parameters:
 *   dep_pattern - NULL-terminated dependency pattern (may contain 0 or 1 '%').
 *   stem        - NULL-terminated stem to substitute for '%' (may be NULL).
 *
 * Returns:
 *   Newly allocated char* containing the expanded dependency name, or NULL
 *   if allocation fails (xmalloc is used so this function never returns NULL
 *   in this codebase). Use free() on the returned pointer.
 */
static char *expand_dep(const char *dep_pattern, const char *stem) {
	if (!dep_pattern) return NULL;
	const char *pct = strchr(dep_pattern, '%');
	if (!pct || !stem) {
		/* No percent or no stem: return a copy */
		return xstrdup(dep_pattern);
	}
	size_t pre = (size_t)(pct - dep_pattern);
	size_t suf = strlen(dep_pattern) - pre - 1;
	size_t stemlen = strlen(stem);
	size_t tot = pre + stemlen + suf;
	char *out = xmalloc(tot + 1);
	/* prefix */
	if (pre) memcpy(out, dep_pattern, pre);
	/* stem */
	if (stemlen) memcpy(out + pre, stem, stemlen);
	/* suffix */
	if (suf) memcpy(out + pre + stemlen, pct + 1, suf);
	out[tot] = '\0';
	return out;
}

/**
 * need_build_for - Decide whether a rule's target needs building.
 *
 * Signature:
 *   int need_build_for(rule_t *r, const char *target, const char *stem)
 *
 * Description:
 *   Determine whether the concrete target file named by 'target' should be
 *   rebuilt according to these rules:
 *     - If the target file does not exist, return 1 (needs build).
 *     - If the rule is .PHONY, return 1.
 *     - For each dependency (r->deps[i]):
 *         * Expand a single '%' using 'stem' if present (via expand_dep).
 *         * If the dependency file does not exist:
 *             - If there is no explicit rule (find_rule) and no pattern rule
 *               (find_pattern_rule) that can produce it, return 1.
 *             - If a rule/pattern exists, assume build orchestration will
 *               handle building it; do not force rebuild here.
 *         * If the dependency file exists and has mtime > target mtime, return 1.
 *     - If none of the above conditions hold, return 0 (up-to-date).
 *
 *   This function does not attempt to recursively determine whether an
 *   available rule will actually produce a newer file; higher-level build
 *   recursion (build_target) is responsible for building dependencies.
 *
 * Parameters:
 *   r      - Pointer to rule_t describing the rule (must be non-NULL).
 *   target - Concrete target filename to check (must be non-NULL).
 *   stem   - Pattern stem for '%' substitution when r is a pattern rule; may be NULL.
 *
 * Returns:
 *   1 if the target needs to be built, 0 if up-to-date.
 *
 * Side effects:
 *   Allocates temporary strings via xmalloc/xstrdup and frees them before return.
 */
static int need_build_for(rule_t *r, const char *target, const char *stem) {
	if (!r || !target) return 1;
	time_t t_target;
	if (file_mtime(target, &t_target) != 0) {
		/* target missing */
		return 1;
	}
	if (is_phony(r)) return 1;
	for (int i = 0; i < r->n_deps; ++i) {
		char *depname = expand_dep(r->deps[i], stem);
		if (!depname) {
			/* xmalloc/xstrdup never return NULL in this codebase, but be defensive */
			return 1;
		}
		time_t tdep;
		if (file_mtime(depname, &tdep) != 0) {
			/* missing dependency: check if a rule can produce it */
			rule_t *rr = find_rule(depname);
			if (!rr) {
				char *s2 = NULL;
				rule_t *pr = find_pattern_rule(depname, &s2);
				if (!pr) {
					free(depname);
					return 1;
				}
				if (s2) free(s2);
			} else {
				/* explicit rule exists: assume build orchestration will handle it */
			}
		} else {
			/* dependency exists as file: compare timestamps */
			time_t t_target_now;
			if (file_mtime(target, &t_target_now) != 0) {
				/* target disappeared between checks: rebuild */
				free(depname);
				return 1;
			}
			if (tdep > t_target_now) {
				free(depname);
				return 1;
			}
		}
		free(depname);
	}
	return 0;
}


/* Run a shell command: expand variables first */
static int run_cmd_line(const char *line, const char *target, const char *first_dep, char **all_deps, int ndeps, const char *stem) {
	const char *shell = get_var("SHELL");
	if (!shell) shell = getenv("MAKE_SHELL");
	if (!shell) shell = SHELL_DEF;
	char *cmd = expand_vars_full(line, target, first_dep, all_deps, ndeps, stem);
	if (!quiet) printf("%s\n", cmd);
	pid_t pid = fork();
	if (pid < 0) { perror("fork"); free(cmd); return -1; }
	if (pid == 0) {
		execl(shell, shell, "-c", cmd, (char*)NULL);
		fprintf(stderr, "exec %s failed: %s\n", shell, strerror(errno));
		_exit(127);
	} else {
		int status;
		if (waitpid(pid, &status, 0) < 0) { perror("waitpid"); free(cmd); return -1; }
		free(cmd);
		if (WIFEXITED(status)) return WEXITSTATUS(status);
		return -1;
	}
}

/* Execute recipes for a rule. If no explicit recipes, may apply builtin implicit rules.
 * Returns 0 on success.
 */
static int execute_recipes(rule_t *r, const char *target, const char *stem) {
	/* Build list of expanded deps for $^ */
	char *deps_expanded[MAX_DEPS];
	int i;
	for (i = 0; i < r->n_deps; i++) {
		char *tmp = NULL;
		char *pct = strchr(r->deps[i], '%');
		if (pct && stem) {
			int pre = pct - r->deps[i];
			int suf = strlen(r->deps[i]) - pre - 1;
			tmp = xmalloc(pre + strlen(stem) + suf + 1);
			strncpy(tmp, r->deps[i], pre); tmp[pre] = 0;
			strcat(tmp, stem);
			strcat(tmp, r->deps[i] + pre + 1);
			deps_expanded[i] = tmp;
		} else deps_expanded[i] = xstrdup(r->deps[i]);
	}
	const char *first_dep = (r->n_deps > 0) ? deps_expanded[0] : NULL;

	if (r->n_recipes > 0) {
		for (i = 0; i < r->n_recipes; i++) {
			int rc = run_cmd_line(r->recipes[i], target, first_dep, deps_expanded, r->n_deps, stem);
			if (rc != 0) {
				for (i = 0; i < r->n_deps; i++) free(deps_expanded[i]);
				return rc;
			}
		}
		for (i = 0; i < r->n_deps; i++) free(deps_expanded[i]);
		return 0;
	}

	/* No explicit recipes: try pattern rule impl or builtin C compile/link */

	/* If this rule is a pattern rule, but we are building a concrete target using it,
	 expand deps and run recipes if pattern rule had recipes (handled above).
	 Now try builtins: if target ends with .o and first dep ends with .c, invoke CC -c ... */
	/* Check for implicit %.o: %.c pattern (either explicit pattern rule or implicit) */
	/* If target is X.o and there's X.c in deps or in filesystem, run compile */
	{
		const char *cc = get_var("CC"); if (!cc) cc = "tcc";
		const char *cflags = get_var("CFLAGS"); if (!cflags) cflags = "-O2";
		const char *ldflags = get_var("LDFLAGS"); if (!ldflags) ldflags = "";
		/* If target ends with .o */
		int tlen = strlen(target);
		if (tlen > 2 && strcmp(target + tlen - 2, ".o") == 0) {
			/* derive stem and .c name */
			char src[MAX_LINE];
			sprintf(src, "%.*s.c", tlen - 2, target); /* target minus .o + .c */
			/* If src exists or is in deps, compile */
			struct stat st;
			if (stat(src, &st) == 0) {
				/* run: $(CC) -c $(CFLAGS) -o $@ $< */
				char cmd[MAX_LINE];
				snprintf(cmd, sizeof(cmd), "%s -c %s -o $@ $<", cc, cflags);
				int rc = run_cmd_line(cmd, target, src, (char**)&src, 1, NULL);
				return rc;
			}
			/* also check expanded deps for a .c */
			for (i = 0; i < r->n_deps; i++) {
				const char *d = deps_expanded[i];
				int dlen = strlen(d);
				if (dlen > 2 && strcmp(d + dlen - 2, ".c") == 0) {
					char cmd[MAX_LINE];
					snprintf(cmd, sizeof(cmd), "%s -c %s -o $@ $<", cc, cflags);
					int rc = run_cmd_line(cmd, target, d, deps_expanded, r->n_deps, stem);
					for (i = 0; i < r->n_deps; i++) free(deps_expanded[i]);
					return rc;
				}
			}
		}
		/* If rule has .o deps and target has no recipe: link program */
		int all_o = 1;
		if (r->n_deps > 0) {
			for (i = 0; i < r->n_deps; i++) {
				const char *d = deps_expanded[i];
				int dlen = strlen(d);
				if (!(dlen > 2 && strcmp(d + dlen - 2, ".o") == 0)) { all_o = 0; break; }
			}
			if (all_o) {
				char cmd[MAX_LINE];
				snprintf(cmd, sizeof(cmd), "%s %s -o $@ $^", cc, ldflags);
				int rc = run_cmd_line(cmd, target, first_dep, deps_expanded, r->n_deps, stem);
				for (i = 0; i < r->n_deps; i++) free(deps_expanded[i]);
				return rc;
			}
		}
	}

	for (i = 0; i < r->n_deps; i++) free(deps_expanded[i]);
	/* Nothing to do */
	return 0;
}

/* Build target: recursively build deps (including pattern-generated ones),
 * then decide whether to run recipe (including builtins).
 */
static int build_target(const char *target) {
	/* If explicit rule exists, use it */
	rule_t *r = find_rule(target);
	char *stem = NULL;
	rule_t *pattern_r = NULL;
	if (!r) {
		pattern_r = find_pattern_rule(target, &stem);
		if (pattern_r) r = pattern_r;
	}
	if (!r) {
		/* no rule: if file exists ok, else error */
		struct stat st;
		if (stat(target, &st) == 0) return 0;
		fprintf(stderr, "No rule to make target '%s' and file missing\n", target);
		return 2;
	}
	/* Build deps */
	int i;
	for (i = 0; i < r->n_deps; i++) {
		/* compute expanded dep name */
		char *depname = NULL;
		char *pct = strchr(r->deps[i], '%');
		if (pct && stem) {
			int pre = pct - r->deps[i];
			int suf = strlen(r->deps[i]) - pre - 1;
			depname = xmalloc(pre + strlen(stem) + suf + 1);
			strncpy(depname, r->deps[i], pre); depname[pre] = 0;
			strcat(depname, stem);
			strcat(depname, r->deps[i] + pre + 1);
		} else depname = xstrdup(r->deps[i]);
		/* If dep corresponds to a rule or pattern rule, build it */
		rule_t *rr = find_rule(depname);
		char *stem2 = NULL;
		rule_t *pr = NULL;
		if (!rr) {
			pr = find_pattern_rule(depname, &stem2);
			if (pr) rr = pr;
		}
		if (rr) {
			int rc = build_target(depname);
			free(depname);
			if (stem2) free(stem2);
			if (rc != 0) return rc;
		} else {
			/* Must exist as file */
			struct stat st;
			if (stat(depname, &st) != 0) {
				fprintf(stderr, "Missing dependency '%s' for target '%s'\n", depname, target);
				free(depname);
				return 2;
			}
			free(depname);
		}
	}

	/* Decide whether to run recipes/builtins */
	if (!need_build_for(r, target, stem)) {
		if (stem) free(stem);
		return 0;
	}
	int rc = execute_recipes(r, target, stem);
	if (stem) free(stem);
	return rc;
}

/* Parser: handle variable forms, multiple recipe lines, pattern rules */
static void parse_makefile(const char *path) {
	FILE *f = fopen(path, "r");
	if (!f) { fprintf(stderr, "cannot open %s: %s\n", path, strerror(errno)); exit(1); }
	char line[MAX_LINE];
	rule_t *cur = NULL;
	while (fgets(line, sizeof(line), f)) {
		/* ignore full-line comments and empty lines */
		char *orig = xstrdup(line);
		trim(line);
		if (line[0] == 0) { free(orig); continue; }
		if (line[0] == '#') { free(orig); continue; }

		/* Recipe line (starts with tab in original) */
		if (orig[0] == '\t') {
			char *rline = orig + 1;
			trim(rline);
			if (!cur) { fprintf(stderr, "Recipe without target\n"); free(orig); exit(1); }
			if (cur->n_recipes >= MAX_RECIPES) { fprintf(stderr, "too many recipes\n"); free(orig); exit(1); }
			cur->recipes[cur->n_recipes++] = xstrdup(rline);
			free(orig);
			continue;
		}

		/* Variable assignment detection: look for ':=' or '+=' or '=' before any colon used for rules */
		{
			char *pos_colon = strchr(orig, ':');
			char *pos_eq = strstr(orig, ":=");
			char *pos_pluseq = strstr(orig, "+=");
			char *pos_eqplain = strchr(orig, '=');
			int handled = 0;
			if (pos_pluseq) {
				/* NAME += value */
				char left[MAX_LINE], right[MAX_LINE];
				int len = pos_pluseq - orig;
				strncpy(left, orig, len); left[len] = 0;
				strcpy(right, pos_pluseq + 2);
				trim(left); trim(right);
				set_var(left, right, 1);
				handled = 1;
			} else if (pos_eq && (pos_colon == NULL || pos_eq < pos_colon)) {
				/* NAME := value */
				char left[MAX_LINE], right[MAX_LINE];
				int len = pos_eq - orig;
				strncpy(left, orig, len); left[len] = 0;
				strcpy(right, pos_eq + 2);
				trim(left); trim(right);
				set_var(left, right, 0);
				handled = 1;
			} else if (pos_eqplain && (pos_colon == NULL || pos_eqplain < pos_colon)) {
				/* NAME = value (treat as immediate for simplicity) */
				char left[MAX_LINE], right[MAX_LINE];
				int len = pos_eqplain - orig;
				strncpy(left, orig, len); left[len] = 0;
				strcpy(right, pos_eqplain + 1);
				trim(left); trim(right);
				set_var(left, right, 0);
				handled = 1;
			}
			if (handled) { free(orig); continue; }
		}

		/* Rule line: target: deps */
		char *col = strchr(orig, ':');
		if (col) {
			char lhs[MAX_LINE], rhs[MAX_LINE];
			int pos = col - orig;
			if (pos < 0) { free(orig); continue; }
			strncpy(lhs, orig, pos); lhs[pos] = 0;
			strcpy(rhs, col + 1);
			trim(lhs); trim(rhs);
			if (strcmp(lhs, ".PHONY") == 0) {
				char *tok = strtok(rhs, " \t");
				while (tok) {
					/* Mark existing or create rule and set phony */
					rule_t *rr = find_rule(tok);
					if (!rr) {
						if (nrules >= MAX_RULES) { fprintf(stderr, "too many rules\n"); free(orig); exit(1); }
						rr = &rules[nrules++];
						rr->target = xstrdup(tok);
						rr->pattern = NULL;
						rr->phony = 1;
						rr->n_deps = 0; rr->n_recipes = 0;
					} else rr->phony = 1;
					tok = strtok(NULL, " \t");
				}
				free(orig);
				continue;
			}
			/* New rule */
			if (nrules >= MAX_RULES) { fprintf(stderr, "too many rules\n"); free(orig); exit(1); }
			cur = &rules[nrules++];
			cur->n_deps = 0; cur->n_recipes = 0; cur->phony = 0;
			/* detect pattern target containing % */
			if (strchr(lhs, '%')) {
				cur->pattern = xstrdup(lhs);
				cur->target = NULL;
			} else {
				cur->pattern = NULL;
				cur->target = xstrdup(lhs);
			}
			/* parse deps tokens */
			char *tok = strtok(rhs, " \t\r\n");
			while (tok) {
				if (cur->n_deps < MAX_DEPS) cur->deps[cur->n_deps++] = xstrdup(tok);
				tok = strtok(NULL, " \t\r\n");
			}
			free(orig);
			continue;
		}

		/* Unknown line -> ignore */
		free(orig);
	}
	fclose(f);
}

/* Command-line */
static void usage(const char *p) {
	fprintf(stderr, "Usage: %s [-f Makefile] [-q] target...\n", p);
	exit(1);
}

int main(int argc, char **argv) {
	int argi = 1;
	while (argi < argc) {
		if (strcmp(argv[argi], "-f") == 0) {
			argi++;
			if (argi >= argc) usage(argv[0]);
			makefile = argv[argi++];
		} else if (strcmp(argv[argi], "-q") == 0) {
			quiet = 1; argi++;
		} else break;
	}
	parse_makefile(makefile);
	if (nrules == 0) { fprintf(stderr, "no rules found in %s\n", makefile); return 1; }
	if (argi >= argc) {
		/* default: first non-pattern rule target if exists, else first rule */
		int i;
		const char *def = NULL;
		for (i = 0; i < nrules; i++) if (rules[i].target) { def = rules[i].target; break; }
		if (!def) def = rules[0].pattern ? "default" : rules[0].target;
		if (!def) { fprintf(stderr, "no default target\n"); return 1; }
		return build_target(def);
	}
	int ret = 0;
	for (; argi < argc; argi++) {
		int rc = build_target(argv[argi]);
		if (rc != 0) { ret = rc; break; }
	}
	return ret;
}
