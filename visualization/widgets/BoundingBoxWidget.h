#pragma once

#include <nanogui/nanogui.h>
#include <functional>

class BoundingBoxWidget : public nanogui::Widget {
public:
    /// Callback signature: xmin, xmax, ymin, ymax
    using Callback = std::function<void(double, double, double, double)>;

    /// Construct a widget with fields for xmin, xmax, ymin, ymax
    BoundingBoxWidget(nanogui::Widget *parent)
        : nanogui::Widget(parent) {
        using nanogui::Alignment;
        using nanogui::Orientation;

        // Grid layout: 4 columns, labels + boxes
        setLayout(new nanogui::GridLayout(Orientation::Horizontal, 4,
                                          Alignment::Middle, 5, 5));

        // X min
        new nanogui::Label(this, "X Min:");
        mXMin = new nanogui::FloatBox<double>(this);
        mXMin->setEditable(true);
        mXMin->setFixedSize({80, 20});
        mXMin->setValue(0.0);
        mXMin->setCallback([this](double v) {
            notifyCallback();
            return true;
        });

        // X max
        new nanogui::Label(this, "X Max:");
        mXMax = new nanogui::FloatBox<double>(this);
        mXMax->setEditable(true);
        mXMax->setFixedSize({80, 20});
        mXMax->setValue(0.0);
        mXMax->setCallback([this](double v) {
            notifyCallback();
            return true;
        });

        // Y min
        new nanogui::Label(this, "Y Min:");
        mYMin = new nanogui::FloatBox<double>(this);
        mYMin->setEditable(true);
        mYMin->setFixedSize({80, 20});
        mYMin->setValue(0.0);
        mYMin->setCallback([this](double v) {
            notifyCallback();
            return true;
        });

        // Y max
        new nanogui::Label(this, "Y Max:");
        mYMax = new nanogui::FloatBox<double>(this);
        mYMax->setEditable(true);
        mYMax->setFixedSize({80, 20});
        mYMax->setValue(0.0);
        mYMax->setCallback([this](double v) {
            notifyCallback();
            return true;
        });
    }

    ~BoundingBoxWidget();

    /// Set callback to be invoked whenever any value changes
    void setCallback(const Callback &cb) {
        mCallback = cb;
    }

    /// Set bounding box values programmatically
    void setValues(double xmin, double xmax, double ymin, double ymax) {
        mXMin->setValue(xmin);
        mXMax->setValue(xmax);
        mYMin->setValue(ymin);
        mYMax->setValue(ymax);
    }

    /// Get current values
    void getValues(double &xmin, double &xmax, double &ymin, double &ymax) const {
        xmin = mXMin->value();
        xmax = mXMax->value();
        ymin = mYMin->value();
        ymax = mYMax->value();
    }

private:
    nanogui::FloatBox<double> *mXMin, *mXMax, *mYMin, *mYMax;
    Callback mCallback = nullptr;

    void notifyCallback() {
        if (mCallback) {
            double xmin, xmax, ymin, ymax;
            getValues(xmin, xmax, ymin, ymax);
            mCallback(xmin, xmax, ymin, ymax);
        }
    }
};
