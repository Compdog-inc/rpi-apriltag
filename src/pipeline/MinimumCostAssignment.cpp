#include "MinimumCostAssignment.h"

#include <cmath>
#include <limits>
#include <stdexcept>

std::vector<size_t> minimumCostAssignment(const std::vector<std::vector<double>> &costs)
{
    const size_t rows = costs.size();
    if (rows == 0)
        return {};
    const size_t columns = costs.front().size();
    if (columns < rows)
        throw std::invalid_argument("Assignment requires at least as many columns as rows");
    for (const auto &row : costs)
    {
        if (row.size() != columns)
            throw std::invalid_argument("Assignment costs must be rectangular");
        for (double cost : row)
            if (!std::isfinite(cost))
                throw std::invalid_argument("Assignment costs must be finite");
    }
    std::vector<double> rowPotential(rows + 1), columnPotential(columns + 1);
    std::vector<size_t> matching(columns + 1), previous(columns + 1);
    for (size_t row = 1; row <= rows; ++row)
    {
        matching[0] = row;
        size_t column = 0;
        std::vector<double> minimum(columns + 1, std::numeric_limits<double>::infinity());
        std::vector<bool> visited(columns + 1, false);
        do
        {
            visited[column] = true;
            const size_t currentRow = matching[column];
            double delta = std::numeric_limits<double>::infinity();
            size_t next = 0;
            for (size_t j = 1; j <= columns; ++j)
            {
                if (visited[j])
                    continue;
                const double cost = costs[currentRow - 1][j - 1] -
                                    rowPotential[currentRow] - columnPotential[j];
                if (cost < minimum[j])
                {
                    minimum[j] = cost;
                    previous[j] = column;
                }
                if (minimum[j] < delta)
                {
                    delta = minimum[j];
                    next = j;
                }
            }
            for (size_t j = 0; j <= columns; ++j)
            {
                if (visited[j])
                {
                    rowPotential[matching[j]] += delta;
                    columnPotential[j] -= delta;
                }
                else
                    minimum[j] -= delta;
            }
            column = next;
        } while (matching[column] != 0);
        do
        {
            const size_t next = previous[column];
            matching[column] = matching[next];
            column = next;
        } while (column != 0);
    }
    std::vector<size_t> result(rows, columns);
    for (size_t column = 1; column <= columns; ++column)
        if (matching[column] != 0)
            result[matching[column] - 1] = column - 1;
    return result;
}
