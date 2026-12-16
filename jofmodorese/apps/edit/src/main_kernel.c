// Startup for the new kernel (edit.exe): the file name is the first argument.

int editMain(char *inputFile);

int main(int argc, char *argv[]) {
    return editMain((argc > 1) ? argv[1] : "");
}
