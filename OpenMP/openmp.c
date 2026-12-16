#include <stdio.h>
#include <stdlib.h>
#include <omp.h>

#define K 10

typedef struct
{
    int roll_no;
    int subj1, subj2, subj3, subj4, subj5;
} Student;

typedef struct
{
    int roll_no;
    int total; // Compared by integer total (out of 500) per spec
    float avg;
} HeapNode;

// Cache-line aligned (64 bytes) to prevent false sharing between threads
typedef struct __attribute__((aligned(64)))
{
    int max;
    int highest_roll;
    int max_subj_idx;

    int min;
    int lowest_roll;
    int min_subj_idx;

    HeapNode top_10[K];
    int heapSize;
} ThreadResult;

const char *subj_names[5] = {"S1", "S2", "S3", "S4", "S5"};

int isBetter(HeapNode a, HeapNode b)
{
    if (a.total != b.total)
    {
        return a.total > b.total;
    }
    return a.roll_no < b.roll_no;
}

void swap(HeapNode *a, HeapNode *b)
{
    HeapNode temp = *a;
    *a = *b;
    *b = temp;
}

void sortTopTen(HeapNode arr[], int size)
{
    for (int i = 0; i < size - 1; i++)
    {
        int swapped = 0;
        for (int j = 0; j < size - i - 1; j++)
        {
            if (isBetter(arr[j + 1], arr[j]))
            {
                swap(&arr[j], &arr[j + 1]);
                swapped = 1;
            }
        }
        if (!swapped)
            break;
    }
}

void minHeapifyDown(HeapNode heap[], int size, int index)
{
    int worst = index;
    int left = 2 * index + 1;
    int right = 2 * index + 2;

    if (left < size && isBetter(heap[worst], heap[left]))
        worst = left;

    if (right < size && isBetter(heap[worst], heap[right]))
        worst = right;

    if (worst != index)
    {
        swap(&heap[index], &heap[worst]);
        minHeapifyDown(heap, size, worst);
    }
}

void minHeapifyUp(HeapNode heap[], int index)
{
    int parent = (index - 1) / 2;
    if (index > 0 && isBetter(heap[parent], heap[index]))
    {
        swap(&heap[index], &heap[parent]);
        minHeapifyUp(heap, parent);
    }
}

int isEarlier(int r1, int s1, int r2, int s2)
{
    if (r1 != r2)
        return r1 < r2;
    return s1 < s2;
}

int benchOpenMP(char *filename)
{
    FILE *file = fopen(filename, "r");
    if (file == NULL)
    {
        printf("File not Found\n");
        return -1;
    }

    // Skip header line safely
    char header[256];
    if (fgets(header, sizeof(header), file) == NULL)
    {
        printf("Header is not skipped! Operation Failed\n");
        fclose(file);
        return -1;
    }

    double start = omp_get_wtime();

    int read = 0;
    int record = 0;
    int capacity = 2000;

    Student *database = (Student *)malloc(sizeof(Student) * capacity);
    if (database == NULL)
    {
        printf("Allocation Failed\n");
        fclose(file);
        return 0;
    }

    while ((read = fscanf(file, "%d,%d,%d,%d,%d,%d",
                          &database[record].roll_no,
                          &database[record].subj1,
                          &database[record].subj2,
                          &database[record].subj3,
                          &database[record].subj4,
                          &database[record].subj5)) == 6)
    {
        record++;
        if (record >= capacity)
        {
            capacity *= 2;
            Student *temp = (Student *)realloc(database, sizeof(Student) * capacity);
            if (temp == NULL)
            {
                printf("Reallocation Failed\n");
                free(database);
                fclose(file);
                return 0;
            }
            database = temp;
        }
    }

    double end = omp_get_wtime();

    long long total = 0;
    long long subj1_total = 0, subj2_total = 0, subj3_total = 0, subj4_total = 0, subj5_total = 0;
    int pass = 0, fail = 0;
    int pass1 = 0, pass2 = 0, pass3 = 0, pass4 = 0, pass5 = 0;
    int max = -1, min = 101;

    int num_threads = omp_get_max_threads();
    ThreadResult *local = (ThreadResult *)aligned_alloc(64, sizeof(ThreadResult) * num_threads);
    for (int t = 0; t < num_threads; t++)
    {
        local[t].max = -1;
        local[t].highest_roll = 0;
        local[t].max_subj_idx = 0;
        local[t].min = 101;
        local[t].lowest_roll = 0;
        local[t].min_subj_idx = 0;
        local[t].heapSize = 0;
    }

    double start_analysis = omp_get_wtime();

#pragma omp parallel for schedule(static) \
    reduction(+ : total, subj1_total, subj2_total, subj3_total, subj4_total, subj5_total, pass, fail, pass1, pass2, pass3, pass4, pass5) \
    reduction(max : max) \
    reduction(min : min)
    for (int i = 0; i < record; i++)
    {
        int tid = omp_get_thread_num();
        ThreadResult *tr = &local[tid];

        int s[5] = {
            database[i].subj1,
            database[i].subj2,
            database[i].subj3,
            database[i].subj4,
            database[i].subj5};

        int student_total = s[0] + s[1] + s[2] + s[3] + s[4];
        total += student_total;

        subj1_total += s[0];
        subj2_total += s[1];
        subj3_total += s[2];
        subj4_total += s[3];
        subj5_total += s[4];

        if ((s[0] >= 50) && (s[1] >= 50) && (s[2] >= 50) && (s[3] >= 50) && (s[4] >= 50))
            pass++;
        else
            fail++;

        if (s[0] >= 50) pass1++;
        if (s[1] >= 50) pass2++;
        if (s[2] >= 50) pass3++;
        if (s[3] >= 50) pass4++;
        if (s[4] >= 50) pass5++;

        for (int j = 0; j < 5; j++)
        {
            if (s[j] > max) max = s[j];
            if (s[j] < min) min = s[j];

            if (s[j] > tr->max || (s[j] == tr->max && isEarlier(database[i].roll_no, j, tr->highest_roll, tr->max_subj_idx)))
            {
                tr->max = s[j];
                tr->highest_roll = database[i].roll_no;
                tr->max_subj_idx = j;
            }

            if (s[j] < tr->min || (s[j] == tr->min && isEarlier(database[i].roll_no, j, tr->lowest_roll, tr->min_subj_idx)))
            {
                tr->min = s[j];
                tr->lowest_roll = database[i].roll_no;
                tr->min_subj_idx = j;
            }
        }

        HeapNode current = {database[i].roll_no, student_total, student_total / 5.0f};
        if (tr->heapSize < K)
        {
            tr->top_10[tr->heapSize] = current;
            minHeapifyUp(tr->top_10, tr->heapSize);
            tr->heapSize++;
        }
        else if (isBetter(current, tr->top_10[0]))
        {
            tr->top_10[0] = current;
            minHeapifyDown(tr->top_10, K, 0);
        }
    }

    // Merge thread-local results
    int highest_roll = 0, max_subj_idx = 0, high_found = 0;
    int lowest_roll = 0, min_subj_idx = 0, low_found = 0;
    HeapNode top_10[K];
    int heapSize = 0;

    for (int t = 0; t < num_threads; t++)
    {
        if (local[t].max == max)
        {
            if (!high_found || isEarlier(local[t].highest_roll, local[t].max_subj_idx, highest_roll, max_subj_idx))
            {
                highest_roll = local[t].highest_roll;
                max_subj_idx = local[t].max_subj_idx;
                high_found = 1;
            }
        }

        if (local[t].min == min)
        {
            if (!low_found || isEarlier(local[t].lowest_roll, local[t].min_subj_idx, lowest_roll, min_subj_idx))
            {
                lowest_roll = local[t].lowest_roll;
                min_subj_idx = local[t].min_subj_idx;
                low_found = 1;
            }
        }

        for (int j = 0; j < local[t].heapSize; j++)
        {
            HeapNode candidate = local[t].top_10[j];
            if (heapSize < K)
            {
                top_10[heapSize] = candidate;
                minHeapifyUp(top_10, heapSize);
                heapSize++;
            }
            else if (isBetter(candidate, top_10[0]))
            {
                top_10[0] = candidate;
                minHeapifyDown(top_10, K, 0);
            }
        }
    }

    double average = (double)total / (record * 5.0);
    double avg_of_subj1 = (double)subj1_total / (double)record;
    double avg_of_subj2 = (double)subj2_total / (double)record;
    double avg_of_subj3 = (double)subj3_total / (double)record;
    double avg_of_subj4 = (double)subj4_total / (double)record;
    double avg_of_subj5 = (double)subj5_total / (double)record;

    double avg_of_S1 = ((double)pass1 / (double)record) * 100.0;
    double avg_of_S2 = ((double)pass2 / (double)record) * 100.0;
    double avg_of_S3 = ((double)pass3 / (double)record) * 100.0;
    double avg_of_S4 = ((double)pass4 / (double)record) * 100.0;
    double avg_of_S5 = ((double)pass5 / (double)record) * 100.0;

    double end_analysis = omp_get_wtime();

    printf("\nStudents: %d\n", record);
    printf("Overall Average: %.4f\n", average);
    printf("Passed %d / Failed: %d\n", pass, fail);
    printf("Subject Average: S1 %.4f S2 %.4f S3 %.4f S4 %.4f S5 %.4f \n", avg_of_subj1, avg_of_subj2, avg_of_subj3, avg_of_subj4, avg_of_subj5);
    printf("Subject pass rate: S1: %.2f%% S2: %.2f%% S3: %.2f%% S4: %.2f%% S5: %.2f%% \n", avg_of_S1, avg_of_S2, avg_of_S3, avg_of_S4, avg_of_S5);
    printf("Highest marks: %d (Roll: %d %s)\n", max, highest_roll, subj_names[max_subj_idx]);
    printf("Lowest marks: %d (Roll: %d %s)\n", min, lowest_roll, subj_names[min_subj_idx]);
    printf("Top 10: ");
    sortTopTen(top_10, heapSize);
    for (int i = 0; i < heapSize; i++)
    {
        printf("roll %d (%.2f) ", top_10[i].roll_no, top_10[i].avg);
    }
    printf("\nStatistical Analysis %lf\n", end_analysis - start_analysis);
    printf("File Analysis: %lf\n", end - start);

    free(local);
    free(database);
    fclose(file);

    return 0;
}

int main(int argc, char *argv[])
{
    printf("Analysis of Small CSV file\n");
    benchOpenMP("small.csv");

    printf("\nAnalysis of Medium CSV file\n");
    benchOpenMP("medium.csv");

    printf("\nAnalysis of Large CSV file\n");
    benchOpenMP("large.csv");

    return 0;
}