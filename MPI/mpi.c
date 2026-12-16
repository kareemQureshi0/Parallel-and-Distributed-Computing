#include <stdio.h>
#include <stdlib.h>
#include <mpi.h>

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

int benchMPI(char *filename, int rank, int size)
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

    // Broadcast total student count so all ranks can compute Scatterv counts/displacements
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

    // Synchronize before starting analysis timer (includes Scatterv + compute + Reduce)
    MPI_Barrier(MPI_COMM_WORLD);
    double start_analysis = MPI_Wtime();

    MPI_Scatterv(database, sendcounts, displs, MPI_BYTE,
                 local_db, local_record * (int)sizeof(Student), MPI_BYTE,
                 0, MPI_COMM_WORLD);

    // Local accumulators: [0]=total, [1..5]=subj1..5, [6]=pass, [7]=fail, [8..12]=pass1..5
    long long local_sums[13] = {0};

    IntLoc local_max = {-1, 2147483647};
    IntLoc local_min = {101, 2147483647};

    HeapNode local_top[K];
    int local_heapSize = 0;

    for (int i = 0; i < local_record; i++)
    {
        int s[5] = {
            local_db[i].subj1,
            local_db[i].subj2,
            local_db[i].subj3,
            local_db[i].subj4,
            local_db[i].subj5};

        int student_total = s[0] + s[1] + s[2] + s[3] + s[4];
        local_sums[0] += student_total;

        for (int j = 0; j < 5; j++)
        {
            local_sums[1 + j] += s[j];
            if (s[j] >= 50)
                local_sums[8 + j]++;

            // Encode location so smaller roll and smaller subject have smaller loc
            int loc_code = local_db[i].roll_no * 10 + j;

            if (s[j] > local_max.val || (s[j] == local_max.val && loc_code < local_max.loc))
            {
                local_max.val = s[j];
                local_max.loc = loc_code;
            }

            if (s[j] < local_min.val || (s[j] == local_min.val && loc_code < local_min.loc))
            {
                local_min.val = s[j];
                local_min.loc = loc_code;
            }
        }

        if ((s[0] >= 50) && (s[1] >= 50) && (s[2] >= 50) && (s[3] >= 50) && (s[4] >= 50))
            local_sums[6]++;
        else
            local_sums[7]++;

        HeapNode current = {local_db[i].roll_no, student_total, student_total / 5.0f};
        if (local_heapSize < K)
        {
            local_top[local_heapSize] = current;
            minHeapifyUp(local_top, local_heapSize);
            local_heapSize++;
        }
        else if (isBetter(current, local_top[0]))
        {
            local_top[0] = current;
            minHeapifyDown(local_top, K, 0);
        }
    }

    // Pad unused slots in local_top so MPI_Gather receives fixed-size blocks cleanly
    for (int i = local_heapSize; i < K; i++)
    {
        local_top[i].roll_no = 2147483647;
        local_top[i].total = -1;
        local_top[i].avg = -1.0f;
    }

    long long global_sums[13] = {0};
    IntLoc global_max, global_min;
    HeapNode *all_tops = NULL;

    if (rank == 0)
        all_tops = (HeapNode *)malloc(sizeof(HeapNode) * K * size);

    MPI_Reduce(local_sums, global_sums, 13, MPI_LONG_LONG, MPI_SUM, 0, MPI_COMM_WORLD);
    MPI_Reduce(&local_max, &global_max, 1, MPI_2INT, MPI_MAXLOC, 0, MPI_COMM_WORLD);
    MPI_Reduce(&local_min, &global_min, 1, MPI_2INT, MPI_MINLOC, 0, MPI_COMM_WORLD);

    MPI_Gather(local_top, K * (int)sizeof(HeapNode), MPI_BYTE,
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

    // Reported analysis time is the slowest rank (MPI_MAX) per spec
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

    free(local_db);
    free(sendcounts);
    free(displs);

    return 0;
}

int main(int argc, char *argv[])
{
    int rank, size;
    MPI_Init(&argc, &argv);
    MPI_Comm_rank(MPI_COMM_WORLD, &rank);
    MPI_Comm_size(MPI_COMM_WORLD, &size);

    if (rank == 0) printf("Analysis of Small CSV file\n");
    benchMPI("small.csv", rank, size);

    if (rank == 0) printf("\nAnalysis of Medium CSV file\n");
    benchMPI("medium.csv", rank, size);

    if (rank == 0) printf("\nAnalysis of Large CSV file\n");
    benchMPI("large.csv", rank, size);

    MPI_Finalize();
    return 0;
}