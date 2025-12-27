#include <stdio.h>
#include <stdlib.h>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#include <string.h>
#include <errno.h>
#include <limits.h>

typedef struct {
    char path[PATH_MAX];  
    char name[NAME_MAX];   
    off_t size;         
} FileInfo;

int compare_by_size(const void *a, const void *b) {
    const FileInfo *file1 = (const FileInfo *)a;
    const FileInfo *file2 = (const FileInfo *)b;
    
    if (file1->size < file2->size) return -1;
    if (file1->size > file2->size) return 1;
    return 0;
}

int compare_by_name(const void *a, const void *b) {
    const FileInfo *file1 = (const FileInfo *)a;
    const FileInfo *file2 = (const FileInfo *)b;
    
    return strcmp(file1->name, file2->name);
}

int collect_files(const char *dir_path, FileInfo **files, int *count, int *capacity) {
    DIR *dir;
    struct dirent *entry;
    struct stat stat_buf;
    char full_path[PATH_MAX];
    
    dir = opendir(dir_path);
    if (!dir) {
        fprintf(stderr, "Не могу открыть каталог '%s': %s\n", dir_path, strerror(errno));
        return 0;
    }
    
    while ((entry = readdir(dir)) != NULL) {
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) {
            continue;
        }
        
        snprintf(full_path, sizeof(full_path), "%s/%s", dir_path, entry->d_name);
        
        if (stat(full_path, &stat_buf) != 0) {
            fprintf(stderr, "Не могу получить информацию о '%s': %s\n", 
                    full_path, strerror(errno));
            continue;
        }
        
        if (S_ISDIR(stat_buf.st_mode)) {
            collect_files(full_path, files, count, capacity);
        } 
        else if (S_ISREG(stat_buf.st_mode)) {
            if (*count >= *capacity) {
                *capacity *= 2;
                *files = realloc(*files, *capacity * sizeof(FileInfo));
                if (!*files) {
                    fprintf(stderr, "Ошибка выделения памяти\n");
                    closedir(dir);
                    return 0;
                }
            }
            
            FileInfo *file = &((*files)[*count]);
            strncpy(file->path, full_path, PATH_MAX - 1);
            strncpy(file->name, entry->d_name, NAME_MAX - 1);
            file->size = stat_buf.st_size;
            (*count)++;
        }
    }
    
    closedir(dir);
    return 1;
}

int copy_file(const char *src_path, const char *dst_path) {
    FILE *src, *dst;
    int ch;
    long bytes_copied = 0;
    
    src = fopen(src_path, "rb");
    if (!src) {
        fprintf(stderr, "Не могу открыть исходный файл '%s': %s\n", 
                src_path, strerror(errno));
        return 0;
    }
    
    dst = fopen(dst_path, "wb");
    if (!dst) {
        fprintf(stderr, "Не могу создать целевой файл '%s': %s\n", 
                dst_path, strerror(errno));
        fclose(src);
        return 0;
    }
    
    while ((ch = fgetc(src)) != EOF) {
        if (fputc(ch, dst) == EOF) {
            fprintf(stderr, "Ошибка записи в файл '%s'\n", dst_path);
            break;
        }
        bytes_copied++;
    }
    
    if (ferror(src)) {
        fprintf(stderr, "Ошибка чтения файла '%s'\n", src_path);
    }
    
    fclose(src);
    fclose(dst);
    
    return 1;
}

int main(int argc, char *argv[]) {
    if (argc != 4) {
        fprintf(stderr, "Использование: %s <исходный_каталог> <критерий> <целевой_каталог>\n", argv[0]);
        fprintf(stderr, "  критерий: 1 - по размеру, 2 - по имени\n");
        return 1;
    }
    
    char *source_dir = argv[1];
    int sort_criteria = atoi(argv[2]);
    char *target_dir = argv[3];
    
    if (sort_criteria != 1 && sort_criteria != 2) {
        fprintf(stderr, "Ошибка: критерий должен быть 1 (по размеру) или 2 (по имени)\n");
        return 1;
    }
    
    struct stat stat_buf;
    if (stat(source_dir, &stat_buf) != 0 || !S_ISDIR(stat_buf.st_mode)) {
        fprintf(stderr, "Ошибка: исходный каталог '%s' не существует\n", source_dir);
        return 1;
    }
    
    if (mkdir(target_dir, 0755) != 0 && errno != EEXIST) {
        fprintf(stderr, "Не могу создать каталог '%s': %s\n", target_dir, strerror(errno));
        return 1;
    }
    
    printf("Начинаем сбор файлов из '%s' и его подкаталогов...\n", source_dir);
    
    int file_count = 0;
    int capacity = 100;
    FileInfo *files = malloc(capacity * sizeof(FileInfo));
    
    if (!files) {
        fprintf(stderr, "Ошибка выделения памяти\n");
        return 1;
    }
    
    if (!collect_files(source_dir, &files, &file_count, &capacity)) {
        free(files);
        return 1;
    }
    
    printf("Найдено файлов: %d\n", file_count);
    
    if (file_count == 0) {
        printf("Файлы не найдены\n");
        free(files);
        return 0;
    }
    
    printf("Сортируем файлы ");
    if (sort_criteria == 1) {
        printf("по размеру...\n");
        qsort(files, file_count, sizeof(FileInfo), compare_by_size);
    } else {
        printf("по имени...\n");
        qsort(files, file_count, sizeof(FileInfo), compare_by_name);
    }
    
    printf("\nКопируем файлы в '%s':\n", target_dir);
    
    int copied_count = 0;
    for (int i = 0; i < file_count; i++) {
        char target_path[PATH_MAX];
        snprintf(target_path, sizeof(target_path), "%s/%s", target_dir, files[i].name);
        
        printf("%d. %s\n", i + 1, files[i].path);
        printf("Имя: %s\n", files[i].name);
        printf("Размер: %ld байт\n", (long)files[i].size);
        
        if (copy_file(files[i].path, target_path)) {
            printf("Статус: Скопирован\n");
            copied_count++;
        } else {
            printf("Статус: Ошибка копирования\n");
        }
        printf("\n");
    }

    printf("Итог: %d из %d файлов успешно скопировано\n", copied_count, file_count);
    
    free(files);
    
    return 0;
}
