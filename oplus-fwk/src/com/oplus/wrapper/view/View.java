package com.oplus.wrapper.view;

public class View {

    private final android.view.View mView;

    public View(android.view.View view) {
        mView = view;
    }

    public ViewRootImpl getViewRootImpl() {
        android.view.ViewRootImpl viewRootImpl = mView.getViewRootImpl();
        if (viewRootImpl == null) {
            return null;
        }
        return new ViewRootImpl(viewRootImpl);
    }


    public boolean isVisibleToUser() {
        return mView.isVisibleToUser();
    }

    public static int[] getLocationOnScreen(android.view.View view) {
        int[] location = new int[2];
        if (view != null) {
            view.getLocationOnScreen(location);
        }
        return location;
    }
}
