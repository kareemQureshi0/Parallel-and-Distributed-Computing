
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <omp.h>

#define SUBJECTS 5
#define TOP 10

const char* subject_names[SUBJECTS] = {
    "S1", "S2", "S3", "S4", "S5"
};

/* Student information */
typedef struct {
    long roll;
    int marks[SUBJECTS];
} Student;

/* Top student information */
typedef struct {
    long roll;
    int total;
} TopStudent;

/* Thread-local results */
typedef struct {
    int highest;
    long high_roll;
    int high_subject;

    int lowest;
    long low_roll;
    int low_subject;

    TopStudent top[TOP];
    int top_count;
} ThreadResult;


/* Check whether candidate should appear first */
int better(TopStudent a, TopStudent b)
{
    if (a.total != b.total)
        return a.total > b.total;

    return a.roll < b.roll;
}


/* Insert student into sorted Top 10 list */
void insert_top(TopStudent list[], int* count,
    TopStudent candidate)
{
    int pos = 0;

    while (pos < *count && !better(candidate, list[pos]))
        pos++;

    if (pos >= TOP)
        return;

    int limit = (*count < TOP) ? *count : TOP - 1;

    for (int i = limit; i > pos; i--)
        list[i] = list[i - 1];

    list[pos] = candidate;

    if (*count < TOP)
        (*count)++;
}


/* Compare locations when marks are equal */
int earlier(long roll1, int sub1,
    long roll2, int sub2)
{
    if (roll1 != roll2)
        return roll1 < roll2;

    return sub1 < sub2;
}


/* Read student records from CSV file */
Student* read_students(const char* filename, long* n)
{
    FILE* fp = fopen(filename, "r");

    if (!fp) {
        perror("File opening failed");
        return NULL;
    }

    char line[1024];

    /* Skip CSV header */
    if (fgets(line, sizeof(line), fp) == NULL) {
        fclose(fp);
        *n = 0;
        return NULL;
    }

    long allocated = 100000;
    *n = 0;

    Student* students =
        malloc(allocated * sizeof(Student));

    if (!students) {
        perror("Memory allocation failed");
        fclose(fp);
        return NULL;
    }

    while (fgets(line, sizeof(line), fp) != NULL) {

        Student s;

        int fields = sscanf(line,
            "%ld,%d,%d,%d,%d,%d",
            &s.roll,
            &s.marks[0],
            &s.marks[1],
            &s.marks[2],
            &s.marks[3],
            &s.marks[4]);

        if (fields != 6) {
            fprintf(stderr, "Invalid CSV row\n");

            free(students);
            fclose(fp);

            return NULL;
        }

        if (*n == allocated) {

            allocated *= 2;

            Student* temp = realloc(
                students,
                allocated * sizeof(Student)
            );

            if (!temp) {
                perror("Memory allocation failed");

                free(students);
                fclose(fp);

                return NULL;
            }

            students = temp;
        }

        students[*n] = s;
        (*n)++;
    }

    fclose(fp);

    return students;
}


/* Main function */
int main(int argc, char* argv[])
{
    if (argc != 2) {
        printf("Usage: %s input.csv\n", argv[0]);
        return 1;
    }

    /* Measure CSV reading time */
    double read_start = omp_get_wtime();

    long n = 0;

    Student* students =
        read_students(argv[1], &n);

    double read_end = omp_get_wtime();

    if (!students) {
        fprintf(stderr, "Unable to load student records.\n");
        return 1;
    }

    if (n == 0) {
        printf("No student records found.\n");
        free(students);
        return 0;
    }

    /* Get maximum available OpenMP threads */
    int threads = omp_get_max_threads();

    ThreadResult* local =
        calloc(threads, sizeof(ThreadResult));

    if (!local) {
        perror("Memory allocation failed");
        free(students);
        return 1;
    }

    /* Initialize thread-local minimum and maximum */
    for (int t = 0; t < threads; t++) {

        local[t].highest = -1;
        local[t].lowest = 101;

        local[t].top_count = 0;
    }

    /* Global reduction variables */
    long long total_sum = 0;
    long long passed = 0;

    long long subject_sum[SUBJECTS] = { 0 };
    long long subject_pass[SUBJECTS] = { 0 };

    int highest = -1;
    int lowest = 101;

    /* Start analysis timer */
    double analysis_start = omp_get_wtime();

    /*
       Parallel student analysis using OpenMP.
       Each thread processes a portion of students.
    */

#pragma omp parallel for schedule(static) \
        reduction(+:total_sum, passed, \
        subject_sum[:SUBJECTS], subject_pass[:SUBJECTS]) \
        reduction(max:highest) \
        reduction(min:lowest)

    for (long i = 0; i < n; i++) {

        int tid = omp_get_thread_num();

        ThreadResult* r = &local[tid];

        Student s = students[i];

        int total = 0;
        int student_pass = 1;

        /* Process five subjects */
        for (int j = 0; j < SUBJECTS; j++) {

            int mark = s.marks[j];

            total += mark;

            /* Global sum reductions */
            total_sum += mark;
            subject_sum[j] += mark;

            /* Subject pass count */
            if (mark >= 50) {
                subject_pass[j]++;
            }
            else {
                student_pass = 0;
            }

            /* Global maximum and minimum */
            if (mark > highest)
                highest = mark;

            if (mark < lowest)
                lowest = mark;

            /* Thread-local highest mark location */
            if (mark > r->highest ||
                (mark == r->highest &&
                    earlier(s.roll, j,
                        r->high_roll,
                        r->high_subject))) {

                r->highest = mark;
                r->high_roll = s.roll;
                r->high_subject = j;
            }

            /* Thread-local lowest mark location */
            if (mark < r->lowest ||
                (mark == r->lowest &&
                    earlier(s.roll, j,
                        r->low_roll,
                        r->low_subject))) {

                r->lowest = mark;
                r->low_roll = s.roll;
                r->low_subject = j;
            }
        }

        /* Count students who passed all subjects */
        if (student_pass)
            passed++;

        /* Thread-local Top 10 */
        TopStudent candidate;

        candidate.roll = s.roll;
        candidate.total = total;

        insert_top(
            r->top,
            &r->top_count,
            candidate
        );
    }

    /* Merge thread-local results */

    long high_roll = 0;
    long low_roll = 0;

    int high_subject = 0;
    int low_subject = 0;

    int high_found = 0;
    int low_found = 0;

    TopStudent final_top[TOP];
    int final_count = 0;

    for (int t = 0; t < threads; t++) {

        ThreadResult* r = &local[t];

        /* Merge highest mark location */
        if (r->highest == highest) {

            if (!high_found ||
                earlier(r->high_roll,
                    r->high_subject,
                    high_roll,
                    high_subject)) {

                high_roll = r->high_roll;
                high_subject = r->high_subject;
                high_found = 1;
            }
        }

        /* Merge lowest mark location */
        if (r->lowest == lowest) {

            if (!low_found ||
                earlier(r->low_roll,
                    r->low_subject,
                    low_roll,
                    low_subject)) {

                low_roll = r->low_roll;
                low_subject = r->low_subject;
                low_found = 1;
            }
        }

        /* Merge Top 10 lists */
        for (int j = 0; j < r->top_count; j++) {

            insert_top(
                final_top,
                &final_count,
                r->top[j]
            );
        }
    }

    /* Stop analysis timer */
    double analysis_end = omp_get_wtime();

    /* Display final results */

    printf("\n========== OPENMP RESULTS ==========\n");

    printf("Students: %ld\n", n);

    printf("Overall average: %.4f\n",
        (double)total_sum / (n * SUBJECTS));

    printf("Highest mark: %d (roll %ld, %s)\n",
        highest,
        high_roll,
        subject_names[high_subject]);

    printf("Lowest mark: %d (roll %ld, %s)\n",
        lowest,
        low_roll,
        subject_names[low_subject]);

    printf("Passed / Failed: %lld / %lld\n",
        passed,
        n - passed);

    /* Subject averages */
    printf("\nSubject averages:\n");

    for (int j = 0; j < SUBJECTS; j++) {

        printf("%s: %.4f\n",
            subject_names[j],
            (double)subject_sum[j] / n);
    }

    /* Subject pass rates */
    printf("\nSubject pass rates:\n");

    for (int j = 0; j < SUBJECTS; j++) {

        printf("%s: %.2f%%\n",
            subject_names[j],
            (double)subject_pass[j] * 100.0 / n);
    }

    /* Display Top 10 students */
    printf("\nTop 10 Students:\n");

    for (int i = 0; i < final_count; i++) {

        printf("%d. Roll %ld | Average: %.2f\n",
            i + 1,
            final_top[i].roll,
            final_top[i].total / 5.0);
    }

    /* Execution times */
    printf("\n========== EXECUTION TIME ==========\n");

    printf("Read time: %.6f seconds\n",
        read_end - read_start);

    printf("Analysis time: %.6f seconds\n",
        analysis_end - analysis_start);

    printf("Total time: %.6f seconds\n",
        (read_end - read_start) +
        (analysis_end - analysis_start));

    printf("Threads used: %d\n", threads);

    /* Release allocated memory */
    free(local);
    free(students);

    return 0;
}
