#include <stdio.h>
#include <stdlib.h>
#include <sys/types.h> 
#include <unistd.h>
#include <sys/wait.h>
#include <sys/stat.h>
#include <string.h>
#include <dirent.h>   // for DIR, dirent, opendir, etc.
#include <errno.h>    // for errno


#define LSH_RL_BUFSIZE 1024
char *lsh_read_line(void)
{
  int bufsize = LSH_RL_BUFSIZE;
  int position = 0;
  char *buffer = malloc(sizeof(char) * bufsize);
  int c;

  if (!buffer) {
    fprintf(stderr, "lsh: allocation error\n");
    exit(EXIT_FAILURE);
  }

  while (1) {
    // Read a character
    c = getchar();

    // If we hit EOF, replace it with a null character and return.
    if (c == EOF || c == '\n') {
      buffer[position] = '\0';
      return buffer;
    } else {
      buffer[position] = c;
    }
    position++;

    // If we have exceeded the buffer, reallocate.
    if (position >= bufsize) {
      bufsize += LSH_RL_BUFSIZE;
      buffer = realloc(buffer, bufsize);
      if (!buffer) {
        fprintf(stderr, "lsh: allocation error\n");
        exit(EXIT_FAILURE);
      }
    }
  }
}



#define LSH_TOK_BUFSIZE 64
#define LSH_TOK_DELIM " \t\r\n\a"
char **lsh_split_line(char *line)
{
  int bufsize = LSH_TOK_BUFSIZE, position = 0;
  char **tokens = malloc(bufsize * sizeof(char*));
  char *token;

  if (!tokens) {
    fprintf(stderr, "lsh: allocation error\n");
    exit(EXIT_FAILURE);
  }

  token = strtok(line, LSH_TOK_DELIM);
  while (token != NULL) {
    tokens[position] = token;
    position++;

    if (position >= bufsize) {
      bufsize += LSH_TOK_BUFSIZE;
      tokens = realloc(tokens, bufsize * sizeof(char*));
      if (!tokens) {
        fprintf(stderr, "lsh: allocation error\n");
        exit(EXIT_FAILURE);
      }
    }

    token = strtok(NULL, LSH_TOK_DELIM);
  }
  tokens[position] = NULL;
  return tokens;
}


int lsh_launch(char **args)
{
  pid_t pid, wpid;

  int status;

  pid = fork();
  if (pid == 0){
    // Child process
    if (execvp(args[0], args) == -1) {
      perror("lsh");
    }
    exit(EXIT_FAILURE);
  } else if (pid < 0) {
    // Error forking
    perror("lsh");
  } else {
    // Parent process
    do {
      wpid = waitpid(pid, &status, WUNTRACED);
    } while (!WIFEXITED(status) && !WIFSIGNALED(status));
  }

  return 1;
}



/*
  Function Declarations for builtin shell commands:
 */
int lsh_cd(char **args);
int lsh_help(char **args);
int lsh_exit(char **args);
int lsh_pwd(char **args);
int lsh_mkdir(char **args);
int lsh_rmdir(char **args);
int lsh_touch(char **args);
int lsh_rm(char **args);
int lsh_rm_r(char **args);
int lsh_hello(char **args);

/*
  List of builtin commands, followed by their corresponding functions.
 */
char *builtin_str[] = {
  "cd",
  "help",
  "exit",
  "pwd",
  "mkdir",
  "rmdir",
  "touch",
  "rm",


};


int (*builtin_func[]) (char **) = {
    &lsh_cd,
    &lsh_help,
    &lsh_exit,
    &lsh_pwd,
    &lsh_mkdir,
    &lsh_rmdir,
    &lsh_touch,
    &lsh_rm,
};

int lsh_num_builtins() {
  return sizeof(builtin_str) / sizeof(char *);
}

/*
  Builtin function implementations.
*/



int remove_directory(const char *path) {
    DIR *d = opendir(path);
    size_t path_len = strlen(path);
    int r = -1;

    if (d) {
        struct dirent *p;
        r = 0;
        while (!r && (p = readdir(d))) {
            int r2 = -1;
            char *buf;
            size_t len;

            if (!strcmp(p->d_name, ".") || !strcmp(p->d_name, ".."))
                continue;

            len = path_len + strlen(p->d_name) + 2;
            buf = malloc(len);
            if (buf) {
                struct stat statbuf;
                snprintf(buf, len, "%s/%s", path, p->d_name);
                if (!stat(buf, &statbuf)) {
                    if (S_ISDIR(statbuf.st_mode))
                        r2 = remove_directory(buf);
                    else
                        r2 = unlink(buf);
                }
                free(buf);
            }
            r = r2;
        }
        closedir(d);
    }

    if (!r)
        r = rmdir(path);

    return r;
}

int lsh_pwd(char **args)
{

    char *pwd = getcwd(NULL, 0);

    if (pwd == NULL) {
        perror("lsh");
        return 1;
    }

    printf("%s\n", pwd);
    free(pwd);
    return 1;
}



int lsh_rm(char **args) {
    if (args[1] == NULL) {
        fprintf(stderr, "lsh: expected argument to \"rm\"\n");
        return 1;
    }

    // Check for -r or -rf flag
    int recursive = 0;
    int i = 1;
    while (args[i] && args[i][0] == '-') {
        if (strcmp(args[i], "-r") == 0 || 
            strcmp(args[i], "-R") == 0 ||
            strcmp(args[i], "-rf") == 0 ||
            strcmp(args[i], "-fr") == 0) {
            recursive = 1;
        } else {
            fprintf(stderr, "lsh: rm: invalid option '%s'\n", args[i]);
            return 1;
        }
        i++;
    }

    // Now process all remaining arguments (files/dirs)
    while (args[i] != NULL) {
        struct stat st;
        if (stat(args[i], &st) != 0) {
            perror("lsh");
            i++;
            continue;
        }

        if (S_ISDIR(st.st_mode)) {
            if (recursive) {
                if (remove_directory(args[i]) != 0) {
                    fprintf(stderr, "lsh: failed to remove directory '%s'\n", args[i]);
                }
            } else {
                fprintf(stderr, "lsh: cannot remove '%s': Is a directory\n", args[i]);
            }
        } else {
            if (unlink(args[i]) != 0) {
                perror("lsh");
            }
        }
        i++;
    }

    return 1;
}

int lsh_touch(char **args)
{

    if (args[1] == NULL) {
        fprintf(stderr, "lsh: expected argument to \"touch\"\n");
        return 1;
    }

    if (access(args[1], F_OK) == 0) {
        fprintf(stderr, "lsh: \"%s\" already exists\n", args[1]);
        return 1;
    }

    FILE *fp = fopen(args[1], "w");
    fclose(fp);

    if (access(args[1], W_OK) != 0) {
        perror("lsh");
        return 1;
    }

    if (access(args[1], R_OK) != 0) {
        perror("lsh");
        return 1;
    }
    



    return 1;
}


int lsh_rmdir(char **args)
{

    if (args[1] == NULL) {
        fprintf(stderr, "lsh: expected argument to \"rmdir\"\n");
        return 1;
    }

    if (rmdir(args[1]) != 0) {
        perror("lsh");
        return 1;
    }

    return 1;
}

int lsh_mkdir(char **args)
{

    if (args[1] == NULL) {
        fprintf(stderr, "lsh: expected argument to \"mkdir\"\n");
        return 1;
    }
    
    if (mkdir(args[1], 0777) != 0) {
        perror("lsh");
        return 1;
    }

    return 1;
}



int lsh_cd(char **args) 
{
    if (args[1] == NULL) {
    fprintf(stderr, "lsh: expected argument to \"cd\"\n");
  } else {
    if (chdir(args[1]) != 0) {
      perror("lsh");
    }
  }
  return 1;
}


int lsh_help(char **args){

  int i;
  printf("Stephen Brennan's LSH\n");
  printf("Type program names and arguments, and hit enter.\n");
  printf("The following are built in:\n");

  for (i = 0; i < lsh_num_builtins(); i++) {
    printf("  %s\n", builtin_str[i]);
  }

  printf("Use the man command for information on other programs.\n");
  return 1;
}

int lsh_exit(char **args)
{
  return 0;
}



int lsh_execute(char **args)
{
  int i;

  if (args[0] == NULL) {
    // An empty command was entered.
    return 1;
  }

  for (i = 0; i < lsh_num_builtins(); i++) {
    if (strcmp(args[0], builtin_str[i]) == 0) {
      return (*builtin_func[i])(args);
    }
  }

  return lsh_launch(args);
}




void lsh_loop(void) {
  char *line;
  char **args;
  int status;

  do {
    printf("> ");
    line = lsh_read_line();
    args = lsh_split_line(line);
    status = lsh_execute(args);

    free(line);
    free(args);
  } while (status);
}



int main(int argc, char **argv)
{
  // Load config files, if any.

  // Run command loop.
  lsh_loop();

  // Perform any shutdown/cleanup.

  return EXIT_SUCCESS;
}

