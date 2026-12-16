#include <stdio.h>
#include <stdlib.h>
#include <mpi.h>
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
    int total;
    float avg;
} HeapNode;

typedef struct
{
    int val;
    int loc;
} IntLoc;

typedef struct __attribute__((aligned(64)))
{
    int max;
    int max_loc;
    int min;
    int min_loc;
    HeapNode top_10[K];
    int heapSize;
} ThreadResult;

const char *subj_names[5] = {"S1", "S2", "S3", "S4", "S5"};

int isBetter(HeapNode a, HeapNode b)
{
    if (a.total != b.total)
        return a.total > b.total;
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

int benchHybrid(char *filename, int rank, int size)
{
    Student *database = NULL;
    int record = 0;
    double read_time = 0.0;

    if (rank == 0)
    {
        FILE *file = fopen(filename, "r");
        if (file == NULL)
        {
            printf("File not Found\n");
            MPI_Abort(MPI_COMM_WORLD, 1);
        }

        char header[256];
        if (fgets(header, sizeof(header), file) == NULL)
        {
            printf("Header is not skipped! Operation Failed\n");
            fclose(file);
            MPI_Abort(MPI_COMM_WORLD, 1);
        }

        double start = MPI_Wtime();

        int capacity = 2000;
        database = (Student *)malloc(sizeof(Student) * capacity);
        if (database == NULL)
        {
            printf("Allocation Failed\n");
            fclose(file);
            MPI_Abort(MPI_COMM_WORLD, 1);
        }

        while (fscanf(file, "%d,%d,%d,%d,%d,%d",
                      &database[record].roll_no,
                      &database[record].subj1,
                      &database[record].subj2,
                      &database[record].subj3,
                      &database[record].subj4,
                      &database[record].subj5) == 6)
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
                    MPI_Abort(MPI_COMM_WORLD, 1);
                }
                database = temp;
            }
        }

        double end = MPI_Wtime();
        read_time = end - start;
        fclose(file);
    }

    MPI_Bcast(&record, 1, MPI_INT, 0, MPI_COMM_WORLD);

    int *sendcounts = (int *)malloc(sizeof(int) * size);
    int *displs = (int *)malloc(sizeof(int) * size);

    int base = record / size;
    int rem = record % size;
    int offset = 0;

    for (int p = 0; p < size; p++)
    {
        int count = base + (p < rem ? 1 : 0);
        sendcounts[p] = count * (int)sizeof(Student);
        displs[p] = offset * (int)sizeof(Student);
        offset += count;
    }

    int local_record = base + (rank < rem ? 1 : 0);
    Student *local_db = (Student *)malloc(sizeof(Student) * (local_record > 0 ? local_record : 1));

    MPI_Barrier(MPI_COMM_WORLD);
    double start_analysis = MPI_Wtime();

    MPI_Scatterv(database, sendcounts, displs, MPI_BYTE,
                 local_db, local_record * (int)sizeof(Student), MPI_BYTE,
                 0, MPI_COMM_WORLD);

    long long total = 0;
    long long subj1_total = 0, subj2_total = 0, subj3_total = 0, subj4_total = 0, subj5_total = 0;
    long long pass = 0, fail = 0;
    long long pass1 = 0, pass2 = 0, pass3 = 0, pass4 = 0, pass5 = 0;

    int num_threads = omp_get_max_threads();
    ThreadResult *t_local = (ThreadResult *)aligned_alloc(64, sizeof(ThreadResult) * num_threads);
    for (int t = 0; t < num_threads; t++)
    {
        t_local[t].max = -1;
        t_local[t].max_loc = 2147483647;
        t_local[t].min = 101;
        t_local[t].min_loc = 2147483647;
        t_local[t].heapSize = 0;
    }

#pragma omp parallel for schedule(static) \
    reduction(+ : total, subj1_total, subj2_total, subj3_total, subj4_total, subj5_total, pass, fail, pass1, pass2, pass3, pass4, pass5)
    for (int i = 0; i < local_record; i++)
    {
        int tid = omp_get_thread_num();
        ThreadResult *tr = &t_local[tid];

        int s[5] = {
            local_db[i].subj1,
            local_db[i].subj2,
            local_db[i].subj3,
            local_db[i].subj4,
            local_db[i].subj5};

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
            int loc_code = local_db[i].roll_no * 10 + j;

            if (s[j] > tr->max || (s[j] == tr->max && loc_code < tr->max_loc))
            {
                tr->max = s[j];
                tr->max_loc = loc_code;
            }

            if (s[j] < tr->min || (s[j] == tr->min && loc_code < tr->min_loc))
            {
                tr->min = s[j];
                tr->min_loc = loc_code;
            }
        }

        HeapNode current = {local_db[i].roll_no, student_total, student_total / 5.0f};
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

    // Merge OpenMP thread results into rank-level MPI buffers (master thread only)
    long long local_sums[13] = {
        total, subj1_total, subj2_total, subj3_total, subj4_total, subj5_total,
        pass, fail, pass1, pass2, pass3, pass4, pass5};

    IntLoc proc_max = {-1, 2147483647};
    IntLoc proc_min = {101, 2147483647};
    HeapNode proc_top[K];
    int proc_heapSize = 0;

    for (int t = 0; t < num_threads; t++)
    {
        if (t_local[t].max > proc_max.val ||
            (t_local[t].max == proc_max.val && t_local[t].max_loc < proc_max.loc))
        {
            proc_max.val = t_local[t].max;
            proc_max.loc = t_local[t].max_loc;
        }

        if (t_local[t].min < proc_min.val ||
            (t_local[t].min == proc_min.val && t_local[t].min_loc < proc_min.loc))
        {
            proc_min.val = t_local[t].min;
            proc_min.loc = t_local[t].min_loc;
        }

        for (int j = 0; j < t_local[t].heapSize; j++)
        {
            HeapNode candidate = t_local[t].top_10[j];
            if (proc_heapSize < K)
            {
                proc_top[proc_heapSize] = candidate;
                minHeapifyUp(proc_top, proc_heapSize);
                proc_heapSize++;
            }
            else if (isBetter(candidate, proc_top[0]))
            {
                proc_top[0] = candidate;
                minHeapifyDown(proc_top, K, 0);
            }
        }
    }

    for (int i = proc_heapSize; i < K; i++)
    {
        proc_top[i].roll_no = 2147483647;
        proc_top[i].total = -1;
        proc_top[i].avg = -1.0f;
    }

    long long global_sums[13] = {0};
    IntLoc global_max, global_min;
    HeapNode *all_tops = NULL;

    if (rank == 0)
        all_tops = (HeapNode *)malloc(sizeof(HeapNode) * K * size);

    MPI_Reduce(local_sums, global_sums, 13, MPI_LONG_LONG, MPI_SUM, 0, MPI_COMM_WORLD);
    MPI_Reduce(&proc_max, &global_max, 1, MPI_2INT, MPI_MAXLOC, 0, MPI_COMM_WORLD);
    MPI_Reduce(&proc_min, &global_min, 1, MPI_2INT, MPI_MINLOC, 0, MPI_COMM_WORLD);

    MPI_Gather(proc_top, K * (int)sizeof(HeapNode), MPI_BYTE,
               all_tops, K * (int)sizeof(HeapNode), MPI_BYTE,
               0, MPI_COMM_WORLD);

    HeapNode top_10[K];
    int heapSize = 0;

    if (rank == 0)
    {
        for (int i = 0; i < K * size; i++)
        {
            if (all_tops[i].total < 0)
                continue;

            if (heapSize < K)
            {
                top_10[heapSize] = all_tops[i];
                minHeapifyUp(top_10, heapSize);
                heapSize++;
            }
            else if (isBetter(all_tops[i], top_10[0]))
            {
                top_10[0] = all_tops[i];
                minHeapifyDown(top_10, K, 0);
            }
        }
    }

    double end_analysis = MPI_Wtime();
    double local_elapsed = end_analysis - start_analysis;
    double max_analysis_time = 0.0;

    MPI_Reduce(&local_elapsed, &max_analysis_time, 1, MPI_DOUBLE, MPI_MAX, 0, MPI_COMM_WORLD);

    if (rank == 0)
    {
        double average = (double)global_sums[0] / (record * 5.0);
        double avg_of_subj1 = (double)global_sums[1] / (double)record;
        double avg_of_subj2 = (double)global_sums[2] / (double)record;
        double avg_of_subj3 = (double)global_sums[3] / (double)record;
        double avg_of_subj4 = (double)global_sums[4] / (double)record;
        double avg_of_subj5 = (double)global_sums[5] / (double)record;

        double avg_of_S1 = ((double)global_sums[8] / (double)record) * 100.0;
        double avg_of_S2 = ((double)global_sums[9] / (double)record) * 100.0;
        double avg_of_S3 = ((double)global_sums[10] / (double)record) * 100.0;
        double avg_of_S4 = ((double)global_sums[11] / (double)record) * 100.0;
        double avg_of_S5 = ((double)global_sums[12] / (double)record) * 100.0;

        int highest_roll = global_max.loc / 10;
        int max_subj_idx = global_max.loc % 10;
        int lowest_roll = global_min.loc / 10;
        int min_subj_idx = global_min.loc % 10;

        printf("\nStudents: %d\n", record);
        printf("Overall Average: %.4f\n", average);
        printf("Passed %lld / Failed: %lld\n", global_sums[6], global_sums[7]);
        printf("Subject Average: S1 %.4f S2 %.4f S3 %.4f S4 %.4f S5 %.4f \n", avg_of_subj1, avg_of_subj2, avg_of_subj3, avg_of_subj4, avg_of_subj5);
        printf("Subject pass rate: S1: %.2f%% S2: %.2f%% S3: %.2f%% S4: %.2f%% S5: %.2f%% \n", avg_of_S1, avg_of_S2, avg_of_S3, avg_of_S4, avg_of_S5);
        printf("Highest marks: %d (Roll: %d %s)\n", global_max.val, highest_roll, subj_names[max_subj_idx]);
        printf("Lowest marks: %d (Roll: %d %s)\n", global_min.val, lowest_roll, subj_names[min_subj_idx]);
        printf("Top 10: ");
        sortTopTen(top_10, heapSize);
        for (int i = 0; i < heapSize; i++)
        {
            printf("roll %d (%.2f) ", top_10[i].roll_no, top_10[i].avg);
        }
        printf("\nStatistical Analysis %lf\n", max_analysis_time);
        printf("File Analysis: %lf\n", read_time);

        free(all_tops);
        free(database);
    }

    free(t_local);
    free(local_db);
    free(sendcounts);
    free(displs);

    return 0;
}

int main(int argc, char *argv[])
{
    int provided, rank, size;
    MPI_Init_thread(&argc, &argv, MPI_THREAD_FUNNELED, &provided);
    MPI_Comm_rank(MPI_COMM_WORLD, &rank);
    MPI_Comm_size(MPI_COMM_WORLD, &size);

    if (rank == 0) printf("Analysis of Small CSV file\n");
    benchHybrid("small.csv", rank, size);

    if (rank == 0) printf("\nAnalysis of Medium CSV file\n");
    benchHybrid("medium.csv", rank, size);

    if (rank == 0) printf("\nAnalysis of Large CSV file\n");
    benchHybrid("large.csv", rank, size);

    MPI_Finalize();
    return 0;
}